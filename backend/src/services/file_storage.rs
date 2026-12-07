use std::io::{self, ErrorKind};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU64, Ordering};
use std::{env, fs};

use cap_fs_ext::{DirExt, FollowSymlinks, MetadataExt, OpenOptionsFollowExt};
use cap_std::ambient_authority;
use cap_std::fs::{Dir, File, Metadata, OpenOptions};
use cap_tempfile::TempDir;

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

    pub fn relocate(&mut self, destination: PathBuf) -> io::Result<()> {
        fs::rename(self.path(), &destination)?;
        self.0 = Some(destination);
        Ok(())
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

pub fn list(directory: &Dir) -> io::Result<Vec<(String, Metadata)>> {
    let mut entries = Vec::new();
    for entry in directory.entries()? {
        let entry = entry?;
        let Ok(name) = entry.file_name().into_string() else {
            continue;
        };
        if valid_name(&name) {
            let metadata = directory.symlink_metadata(&name)?;
            if ordinary_entry(&metadata) {
                entries.push((name, metadata));
            }
        }
    }
    Ok(entries)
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

pub fn create(parent: &Dir, name: &str, directory: bool) -> io::Result<()> {
    if directory {
        parent.create_dir(name)
    } else {
        create_file(parent, name).map(drop)
    }
}

pub fn create_file(parent: &Dir, name: &str) -> io::Result<File> {
    parent.open_with(name, OpenOptions::new().write(true).create_new(true))
}

pub fn remove(parent: &Dir, name: &str) -> io::Result<()> {
    if entry_metadata(parent, name)?.is_dir() {
        remove_tree(parent, name)
    } else {
        parent.remove_file(name)
    }
}

fn remove_tree(parent: &Dir, name: impl AsRef<Path>) -> io::Result<()> {
    let directory = open_child_directory(parent, &name)?;
    for entry in directory.entries()? {
        let child = entry?.file_name();
        let metadata = directory.symlink_metadata(&child)?;
        if metadata.is_dir() && ordinary_entry(&metadata) {
            remove_tree(&directory, &child)?;
        } else if metadata.is_dir() {
            directory.remove_dir(&child)?;
        } else {
            directory.remove_file_or_symlink(&child)?;
        }
    }
    drop(directory);
    parent.remove_dir(name)
}

pub fn require_absent(parent: &Dir, name: &str) -> io::Result<()> {
    match parent.symlink_metadata(name) {
        Err(error) if error.kind() == ErrorKind::NotFound => Ok(()),
        Err(error) => Err(error),
        Ok(_) => Err(ErrorKind::AlreadyExists.into()),
    }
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

pub fn move_entry(source: &Dir, name: &str, target: &Dir, new_name: &str) -> io::Result<()> {
    entry_metadata(source, name)?;
    require_absent(target, new_name)?;
    source.rename(name, target, new_name)
}

pub fn copy(
    source: &Dir,
    name: &str,
    target: &Dir,
    new_name: &str,
    staging: &Dir,
) -> io::Result<()> {
    require_absent(target, new_name)?;
    let staged = TempDir::new_in(staging)?;
    copy_entry(source, name, &staged, "entry")?;
    move_entry(&staged, "entry", target, new_name)
}

fn copy_entry(source: &Dir, name: &str, target: &Dir, new_name: &str) -> io::Result<()> {
    if entry_metadata(source, name)?.is_dir() {
        let source_directory = open_child_directory(source, name)?;
        target.create_dir(new_name)?;
        let target_directory = open_child_directory(target, new_name)?;
        for entry in source_directory.entries()? {
            let name = entry?
                .file_name()
                .into_string()
                .map_err(|_| ErrorKind::InvalidInput)?;
            if !valid_name(&name) {
                return Err(ErrorKind::InvalidInput.into());
            }
            copy_entry(&source_directory, &name, &target_directory, &name)?;
        }
    } else {
        io::copy(
            &mut open_file(source, name)?,
            &mut create_file(target, new_name)?,
        )?;
    }
    Ok(())
}
