use rubato::audioadapter_buffers::direct::InterleavedSlice;
use rubato::{Fft, FixedSync, Resampler};
use std::env;
use std::io::{self, Cursor};
use std::path::Path;
use std::time::Instant;
use symphonia::core::formats::{TrackType, probe::Hint};
use symphonia::core::io::MediaSourceStream;
use whisper_rs::{FullParams, SamplingStrategy, WhisperContext, WhisperContextParameters};

const SAMPLE_RATE: usize = 16_000;

pub enum TranscriptionError {
    InvalidAudio,
    Recognition,
}

pub async fn transcribe(
    audio: impl AsRef<[u8]> + Send + Sync + 'static,
) -> Result<String, TranscriptionError> {
    tokio::task::spawn_blocking(move || {
        let samples = decode(audio).map_err(|_| TranscriptionError::InvalidAudio)?;
        recognize(&samples).map_err(|error| {
            eprintln!("Speech transcription failed: {error}");
            TranscriptionError::Recognition
        })
    })
    .await
    .map_err(|error| {
        eprintln!("Speech transcription worker failed: {error}");
        TranscriptionError::Recognition
    })?
}

fn decode(
    data: impl AsRef<[u8]> + Send + Sync + 'static,
) -> Result<Vec<f32>, Box<dyn std::error::Error>> {
    let input = MediaSourceStream::new(Box::new(Cursor::new(data)), Default::default());
    let mut format = symphonia::default::get_probe().probe(
        &Hint::new(),
        input,
        Default::default(),
        Default::default(),
    )?;
    let track = format
        .default_track(TrackType::Audio)
        .ok_or_else(|| io::Error::other("Die Datei enthält keine Audiospur."))?;
    let track_id = track.id;
    let codec = track
        .codec_params
        .as_ref()
        .and_then(|params| params.audio())
        .ok_or_else(|| io::Error::other("Die Audiospur hat keinen unterstützten Codec."))?;
    let mut decoder =
        symphonia::default::get_codecs().make_audio_decoder(codec, &Default::default())?;
    let mut interleaved = Vec::<f32>::new();
    let mut samples = Vec::new();
    let mut rate = 0;

    while let Some(packet) = format.next_packet()? {
        if packet.track_id != track_id {
            continue;
        }
        let audio = decoder.decode(&packet)?;
        let spec = audio.spec();
        if rate != 0 && rate != spec.rate() {
            return Err(
                io::Error::other("Die Abtastrate wechselt innerhalb der Audiospur.").into(),
            );
        }
        rate = spec.rate();
        let channels = spec.channels().count();
        interleaved.resize(audio.samples_interleaved(), 0.0);
        audio.copy_to_slice_interleaved(&mut interleaved);
        samples.extend(
            interleaved
                .chunks_exact(channels)
                .map(|frame| frame.iter().sum::<f32>() / channels as f32),
        );
    }

    if samples.is_empty() || rate == 0 {
        return Err(io::Error::other("Die Datei enthält keine Audiodaten.").into());
    }
    if rate as usize != SAMPLE_RATE {
        let frames = samples.len();
        let input = InterleavedSlice::new(&samples, 1, frames)?;
        let mut resampler = Fft::new(rate as usize, SAMPLE_RATE, 1024, 1, FixedSync::Input)?;
        samples = resampler.process_all(&input, frames, None)?.take_data();
    }
    if samples.is_empty() {
        return Err(io::Error::other("Die Aufnahme ist zu kurz.").into());
    }
    Ok(samples)
}

fn recognize(samples: &[f32]) -> Result<String, Box<dyn std::error::Error>> {
    let path = Path::new(env!("CARGO_MANIFEST_DIR")).join("../models/speech/ggml-medium-q5_0.bin");
    let use_gpu =
        !env::var("MISA_SPEECH_USE_GPU").is_ok_and(|value| value.eq_ignore_ascii_case("false"));
    let mut options = WhisperContextParameters::default();
    options.use_gpu(use_gpu);
    let load_started = Instant::now();
    let context = WhisperContext::new_with_params(path, options)?;
    let mut state = context.create_state()?;
    // Whisper protokolliert den zugewiesenen Modellpuffer und die Backend-Initialisierung.
    eprintln!(
        "Whisper: Modellladezeit einschließlich State: {} ms.",
        load_started.elapsed().as_millis()
    );
    let threads = std::thread::available_parallelism().map_or(1, |count| count.get().min(8) as i32);
    let mut params = FullParams::new(SamplingStrategy::Greedy { best_of: 1 });
    params.set_language(Some("de"));
    params.set_n_threads(threads);
    params.set_print_progress(false);
    params.set_print_realtime(false);
    params.set_print_timestamps(false);
    let transcription_started = Instant::now();
    state.full(params, samples)?;
    eprintln!(
        "Whisper: Transkriptionszeit: {} ms.",
        transcription_started.elapsed().as_millis()
    );

    let mut text = Vec::new();
    for segment in state.as_iter() {
        text.extend_from_slice(segment.to_bytes()?);
    }
    Ok(String::from_utf8(text)?)
}
