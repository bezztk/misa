use std::io::{self, ErrorKind};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU64, Ordering};
use std::{env, fs};

use cap_fs_ext::{DirExt, FollowSymlinks, MetadataExt, OpenOptionsFollowExt};
use cap_std::ambient_authority;
use cap_std::fs::{Dir, File, Metadata, OpenOptions};

pub fn app_data_path() -> io::Result<PathBuf> {
    env::var_os("MISA_APP_DATA_DIR")
        .map(PathBuf::from)
        .or_else(|| env::var_os("LOCALAPPDATA").map(|path| PathBuf::from(path).join("misa")))
        .ok_or_else(|| io::Error::other("MISA_APP_DATA_DIR or LOCALAPPDATA must be set"))
}

pub fn open_app_data() -> io::Result<Dir> {
    let path = app_data_path()?;
    Dir::create_ambient_dir_all(&path, ambient_authority())?;
    Dir::open_ambient_dir(path, ambient_authority())
}

pub fn temporary_name(prefix: &str, suffix: &str) -> String {
    static NEXT_NUMBER: AtomicU64 = AtomicU64::new(1);
    let process_id = std::process::id();
    let number = NEXT_NUMBER.fetch_add(1, Ordering::Relaxed);
    format!("{prefix}{process_id}-{number}{suffix}")
}

pub struct StagingDirectory(Option<PathBuf>);

impl StagingDirectory {
    pub fn new(root: &Path) -> io::Result<Self> {
        fs::create_dir_all(root)?;
        loop {
            let path = root.join(temporary_name(".import-", ""));
            match fs::create_dir(&path) {
                Ok(()) => return Ok(Self(Some(path))),
                Err(error) if error.kind() == ErrorKind::AlreadyExists => continue,
                Err(error) => return Err(error),
            }
        }
    }

    pub fn path(&self) -> &Path {
        self.0.as_deref().unwrap()
    }

    pub fn keep(mut self) {
        self.0.take();
    }
}

impl Drop for StagingDirectory {
    fn drop(&mut self) {
        if let Some(path) = self.0.take()
            && let Err(error) = fs::remove_dir_all(path)
        {
            eprintln!("Could not remove temporary storage: {error}");
        }
    }
}

pub fn valid_name(name: &str) -> bool {
    !name.is_empty()
        && name != "."
        && name != ".."
        && !name.contains(['/', '\\', ':', '\0'])
        && (!cfg!(windows) || !name.ends_with(['.', ' ']))
}

fn ordinary_entry(metadata: &Metadata) -> bool {
    #[cfg(windows)]
    {
        use cap_std::fs::MetadataExt;
        const FILE_ATTRIBUTE_REPARSE_POINT: u32 = 0x400;
        if metadata.file_attributes() & FILE_ATTRIBUTE_REPARSE_POINT != 0 {
            return false;
        }
    }
    metadata.is_file() || metadata.is_dir()
}

pub fn open_directory(root: &Dir, path: &str) -> io::Result<Dir> {
    let mut directory = root.try_clone()?;
    if !path.is_empty() {
        for name in path.split('/') {
            if !valid_name(name) {
                return Err(ErrorKind::InvalidInput.into());
            }
            directory = open_child_directory(&directory, name)?;
        }
    }
    Ok(directory)
}

fn open_child_directory(parent: &Dir, name: impl AsRef<Path>) -> io::Result<Dir> {
    let name = name.as_ref();
    if !entry_metadata(parent, name)?.is_dir() {
        return Err(ErrorKind::NotADirectory.into());
    }
    let directory = parent.open_dir_nofollow(name)?;
    if !ordinary_entry(&directory.dir_metadata()?) {
        return Err(ErrorKind::PermissionDenied.into());
    }
    Ok(directory)
}

pub fn open_parent<'a>(root: &Dir, path: &'a str) -> io::Result<(Dir, &'a str)> {
    let (parent, name) = path.rsplit_once('/').unwrap_or(("", path));
    if path.starts_with('/') || !valid_name(name) {
        return Err(ErrorKind::InvalidInput.into());
    }
    Ok((open_directory(root, parent)?, name))
}

pub fn entry_metadata(parent: &Dir, name: impl AsRef<Path>) -> io::Result<Metadata> {
    let metadata = parent.symlink_metadata(name)?;
    if !ordinary_entry(&metadata) {
        return Err(ErrorKind::PermissionDenied.into());
    }
    Ok(metadata)
}

pub fn open_file(parent: &Dir, name: &str) -> io::Result<File> {
    if !entry_metadata(parent, name)?.is_file() {
        return Err(ErrorKind::InvalidInput.into());
    }
    let file = parent.open_with(
        name,
        OpenOptions::new().read(true).follow(FollowSymlinks::No),
    )?;
    let metadata = file.metadata()?;
    if !metadata.is_file() || !ordinary_entry(&metadata) {
        return Err(ErrorKind::PermissionDenied.into());
    }
    Ok(file)
}

pub fn rename(parent: &Dir, name: &str, new_name: &str) -> io::Result<()> {
    let source = entry_metadata(parent, name)?;
    if name == new_name {
        return Ok(());
    }
    match parent.symlink_metadata(new_name) {
        Err(error) if error.kind() == ErrorKind::NotFound => (),
        Err(error) => return Err(error),
        Ok(target)
            if cfg!(windows)
                && name.to_lowercase() == new_name.to_lowercase()
                && source.dev() == target.dev()
                && source.ino() == target.ino() =>
        {
            ()
        }
        Ok(_) => return Err(ErrorKind::AlreadyExists.into()),
    }
    parent.rename(name, parent, new_name)
}
