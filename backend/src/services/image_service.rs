use std::io::{BufRead, Seek};

use chrono::NaiveDateTime;
use image::codecs::webp::WebPEncoder;
use image::imageops::FilterType;
use image::{DynamicImage, ImageDecoder, ImageEncoder, ImageReader, ImageResult};

pub const THUMBNAIL_SIZE: u32 = 256;

pub fn reader(input: impl BufRead + Seek) -> std::io::Result<ImageReader<impl BufRead + Seek>> {
    ImageReader::new(input).with_guessed_format()
}

pub fn decode(
    reader: ImageReader<impl BufRead + Seek>,
) -> ImageResult<(DynamicImage, Option<NaiveDateTime>)> {
    let mut decoder = reader.into_decoder()?;
    let orientation = decoder.orientation()?;
    let captured_at = decoder
        .exif_metadata()?
        .and_then(|bytes| exif::Reader::new().read_raw(bytes).ok())
        .and_then(|metadata| {
            let field = metadata.get_field(exif::Tag::DateTimeOriginal, exif::In::PRIMARY)?;
            let exif::Value::Ascii(values) = &field.value else {
                return None;
            };
            let date = std::str::from_utf8(values.first()?).ok()?;
            NaiveDateTime::parse_from_str(date.trim(), "%Y:%m:%d %H:%M:%S").ok()
        });
    let mut image = DynamicImage::from_decoder(decoder)?;
    image.apply_orientation(orientation);
    Ok((image, captured_at))
}

pub fn fit(image: DynamicImage, width: u32, height: u32) -> DynamicImage {
    if image.width() > width || image.height() > height {
        image.resize(width, height, FilterType::Lanczos3)
    } else {
        image
    }
}

pub fn crop(image: &DynamicImage, width: u32, height: u32) -> DynamicImage {
    let (source_width, source_height) = (u64::from(image.width()), u64::from(image.height()));
    let (target_width, target_height) = (u64::from(width), u64::from(height));
    let crop_width = source_width
        .min(source_height * target_width / target_height)
        .max(1) as u32;
    let crop_height = source_height
        .min(source_width * target_height / target_width)
        .max(1) as u32;
    image
        .crop_imm(
            (image.width() - crop_width) / 2,
            (image.height() - crop_height) / 2,
            crop_width,
            crop_height,
        )
        .resize_exact(width, height, FilterType::Lanczos3)
}

pub fn thumbnail(image: &DynamicImage) -> ImageResult<Vec<u8>> {
    encode_webp(&crop(image, THUMBNAIL_SIZE, THUMBNAIL_SIZE))
}

pub fn encode_webp(image: &DynamicImage) -> ImageResult<Vec<u8>> {
    let rgba = image.to_rgba8();
    let mut bytes = Vec::new();
    WebPEncoder::new_lossless(&mut bytes).write_image(
        rgba.as_raw(),
        rgba.width(),
        rgba.height(),
        image::ExtendedColorType::Rgba8,
    )?;
    Ok(bytes)
}
