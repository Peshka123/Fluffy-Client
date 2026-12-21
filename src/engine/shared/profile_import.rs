use std::{fs, io, path::{Path, PathBuf}, time::{SystemTime, UNIX_EPOCH}};
use std::os::windows::fs::MetadataExt;
use std::collections::{BTreeMap, HashSet};
use std::io::Read;

const SETTINGS: &[&str] = &["settings_ddnet.cfg","settings_FluffyClient.cfg","settings_tclient.cfg",
    "tclient_chatbinds.cfg","tclient_profiles.cfg","tclient_warlist.cfg","ui_theme.cfg","autoexec.cfg"];
const ASSETS: &[&str] = &["assets","audio","skins","skins7","themes","mapres","menuimages","fonts",
    "FluffyClient/animated_gunpacks","FluffyClient/configs","FluffyClient/backgrounds",
    "downloadedskins","maps","maps7","downloadedmaps","editor","countryflags","communityicons",
    "FluffyClient/sounds","FluffyClient/keystrokes","tclient/fonts"];
const SHEETS: &[&str] = &["game.png","emoticons.png","extras.png","hud.png","particles.png",
    "gui_cursor.png","gui_icons.png","gui_buttons.png","strong_weak.png","race_flag.png",
    "arrow.png","blob.png","deadtee.png","gui_logo.png","background_noise.png","touch_controls.json",
    "FluffyClient/ActayWide-Bold.otf","FluffyClient/gui_logo.png","FluffyClient/bc_icon.png",
    "FluffyClient/bc_dev_icon.png","FluffyClient/bc_fake_icon.png","FluffyClient/bc_light_icon.png",
    "FluffyClient/trollface.png","tclient/gui_logo.png"];
// Keys are paths inside the new profile. Values are the exact files the player previewed.
type Files = BTreeMap<PathBuf, PathBuf>;

fn check(path: &Path) -> io::Result<Option<fs::Metadata>> {
    match fs::symlink_metadata(path) {
        Ok(m) if m.file_attributes() & 0x400 != 0 => Err(io::Error::other(format!("Ссылка или точка подключения: {}", path.display()))),
        Ok(m) => Ok(Some(m)),
        Err(e) if e.kind() == io::ErrorKind::NotFound => Ok(None),
        Err(e) => Err(e),
    }
}

fn collect(root: &Path, rel: &Path, list: &mut Vec<PathBuf>) -> io::Result<()> {
    let path = root.join(rel);
    let Some(meta) = check(&path)? else {return Ok(())};
    if meta.is_dir() {
        for entry in fs::read_dir(path)? {
            collect(root, &rel.join(entry?.file_name()), list)?;
        }
    } else if meta.is_file() {
        let ext = rel.extension().unwrap_or_default().to_string_lossy().to_ascii_lowercase();
        let config = (rel.starts_with("FluffyClient/configs") || rel.starts_with("FluffyClient/animated_gunpacks"))
            && matches!(ext.as_str(),"cfg"|"json");
        if rel.components().count() == 1 || config || matches!(ext.as_str(),
            "png"|"webp"|"jpg"|"jpeg"|"gif"|"ogg"|"opus"|"mp3"|"wav"|"wv"|"flac"|"map"|"ttf"|"otf"|"ttc"|"json"|"rules"|"webm"|"mp4"|"avi"|"mov"|"mkv") {
            list.push(rel.to_owned());
        }
    }
    Ok(())
}

fn source_path(src: &Path, rel: &Path) -> io::Result<PathBuf> {
    let path = src.join(rel);
    if rel == Path::new("settings_FluffyClient.cfg") && check(&path)?.is_none() {
        let legacy = src.join("settings_BestClient.cfg");
        if check(&legacy)?.is_some_and(|m| m.is_file()) {return Ok(legacy);}
    }
    Ok(path)
}

fn scan_root(src: &Path, dst: &Path, cfg_only: bool) -> io::Result<Vec<PathBuf>> {
    let mut list = Vec::new();
    if !check(src)?.is_some_and(|m| m.is_dir()) {return Err(io::Error::other("Папка не найдена"));}
    check(dst)?;
    if dst.exists() && fs::canonicalize(src)? == fs::canonicalize(dst)? {
        return Err(io::Error::other("Выберите старую установку, а не текущую."));
    }
    check(&src.join("FluffyClient"))?;
    for name in SETTINGS.iter().chain(["FluffyClient/hud_layout.cfg","FluffyClient/voice_muted.cfg"].iter()) {
        if check(&source_path(src, Path::new(name))?)?.is_some_and(|m|m.is_file()) {list.push(PathBuf::from(name));}
    }
    if !cfg_only {
        for name in ASSETS {collect(src,Path::new(name),&mut list)?;}
        for name in SHEETS {
            if check(&src.join(name))?.is_some_and(|m| m.is_file()) {list.push(PathBuf::from(name));}
        }
    }
    Ok(list)
}

fn same_file(a: &Path, b: &Path) -> io::Result<bool> {
    let Some(meta) = check(b)? else {return Ok(false)};
    if !meta.is_file() || meta.len() != fs::metadata(a)?.len() {return Ok(false);}
    let (mut left, mut right) = (fs::File::open(a)?, fs::File::open(b)?);
    let (mut x, mut y) = ([0u8; 16384], [0u8; 16384]);
    loop {
        let n = left.read(&mut x)?;
        if n == 0 {return Ok(right.read(&mut y)? == 0);}
        right.read_exact(&mut y[..n])?;
        if x[..n] != y[..n] {return Ok(false);}
    }
}

fn plan(src: &Path, dst: &Path, cfg_only: bool) -> io::Result<(Files, usize)> {
    if !check(src)?.is_some_and(|m| m.is_dir()) {return Err(io::Error::other("Папка не найдена"));}
    let mut roots = vec![];
    if !cfg_only {
        // Match the portable client's search order. Never follow arbitrary storage.cfg paths.
        for sub in ["user", "data"] {
            let folder = src.join(sub);
            if check(&folder)?.is_some_and(|m| m.is_dir()) {roots.push(folder);}
        }
    }
    roots.push(src.to_owned());
    let mut list = Files::new();
    let mut seen = HashSet::new();
    for root in roots {
        let data = root == src.join("data");
        for rel in scan_root(&root,dst,cfg_only)? {
            if !seen.insert(rel.to_string_lossy().to_lowercase()) {continue;}
            let origin = source_path(&root,&rel)?;
            // Don't shadow the new client's stock assets with identical old copies.
            if data && same_file(&origin,&dst.with_file_name("data").join(&rel))? {continue;}
            list.insert(rel,origin);
        }
    }
    let mut replaced = 0;
    for rel in list.keys() {
        let mut path = dst.to_owned();
        for part in rel.components() {
            path.push(part);
            if let Some(meta) = check(&path)? {
                if path == dst.join(rel) {
                    if !meta.is_file() {return Err(io::Error::other(format!("Конфликт: {}",path.display())));}
                    replaced += 1;
                } else if !meta.is_dir() {return Err(io::Error::other(format!("Не папка: {}",path.display())));}
            }
        }
    }
    Ok((list,replaced))
}

fn transfer(dst: &Path, files: &Files) -> io::Result<PathBuf> {
    let stamp = SystemTime::now().duration_since(UNIX_EPOCH).unwrap_or_default().as_millis();
    let backup = dst.with_file_name(format!("Fluffy-backup-{stamp}"));
    fs::create_dir(&backup)?;
    let stage = backup.join("incoming");
    let old = backup.join("user");
    fs::create_dir(&stage)?;
    fs::create_dir(&old)?;
    let mut done = Vec::<PathBuf>::new();
    let result = (|| -> io::Result<()> {
        for rel in files.keys() {
            let tmp = stage.join(rel);
            fs::create_dir_all(tmp.parent().unwrap())?;
            fs::copy(&files[rel], &tmp)?;
            fs::create_dir_all(dst.join(rel).parent().unwrap())?;
            if dst.join(rel).exists() {fs::create_dir_all(old.join(rel).parent().unwrap())?;}
        }
        for rel in files.keys() {
            let target = dst.join(rel);
            if target.exists() {fs::rename(&target,old.join(rel))?;}
            done.push(rel.clone());
            fs::rename(stage.join(rel),target)?;
        }
        Ok(())
    })();
    if let Err(e) = result {
        let mut ok = true;
        for rel in done.iter().rev() {
            let target = dst.join(rel);
            if !stage.join(rel).exists() {ok &= fs::rename(&target,stage.join(rel)).is_ok();}
            if old.join(rel).exists() {ok &= fs::rename(old.join(rel),target).is_ok();}
        }
        return Err(io::Error::other(format!("{e}\n{}\n{}", if ok {"Изменения отменены."} else {"Проверьте резервную копию."},backup.display())));
    }
    // Only the empty staging directories created above remain.
    let _ = fs::remove_dir_all(stage);
    Ok(backup)
}

type FolderPicker = unsafe extern "C" fn(*mut u16, usize) -> i32;
#[link(name="user32")]
extern "system" { fn MessageBoxW(owner: usize, msg: *const u16, title: *const u16, flags: u32) -> i32; }
fn wide(s: &str) -> Vec<u16> {s.encode_utf16().chain([0]).collect()}
fn message(msg: &str, flags: u32) -> i32 {
    unsafe { MessageBoxW(0,wide(msg).as_ptr(),wide("Fluffy Rust — Перенос настроек и ассетов").as_ptr(),flags) }
}
fn choose(picker: FolderPicker) -> io::Result<Option<PathBuf>> {
    use std::os::windows::ffi::OsStringExt;
    let mut path = vec![0u16; 32768];
    match unsafe {picker(path.as_mut_ptr(),path.len())} {
        0 => return Ok(None),
        1 => {},
        _ => return Err(io::Error::other("Не удалось открыть выбранную папку.")),
    }
    let n = path.iter().position(|&x| x == 0).unwrap_or(path.len());
    Ok(Some(std::ffi::OsString::from_wide(&path[..n]).into()))
}
fn nearby_game() -> Option<PathBuf> {
    let exe = std::env::current_exe().ok()?;
    let dir = exe.parent()?.parent()?.join("completed best");
    (dir.join("user").is_dir() || dir.join("data").is_dir()).then_some(dir)
}

#[no_mangle]
pub extern "C" fn fluffy_profile_nearby() -> bool {nearby_game().is_some()}

fn source_folder(mode: i32, picker: FolderPicker) -> io::Result<Option<PathBuf>> {
    let src = if mode == 2 {
        nearby_game().ok_or_else(||io::Error::other("Папка completed best не найдена"))?
    } else if mode == 1 {
        PathBuf::from(std::env::var_os("APPDATA").ok_or_else(|| io::Error::other("APPDATA не найден"))?).join("DDNet")
    } else {
        let Some(folder) = choose(picker)? else {return Ok(None)};
        folder
    };
    Ok(Some(src))
}

fn run(cfg_only: bool, picker: FolderPicker) -> io::Result<()> {
    let dst = std::env::current_exe()?.with_file_name("user");
    let Some(src) = source_folder(i32::from(cfg_only), picker)? else {return Ok(())};
    let (files,replaced) = plan(&src,&dst,cfg_only)?;
    if files.is_empty() {return Err(io::Error::other("Настройки и ассеты не найдены."));}
    if message(&format!("Из {}\nВ {}\n\nФайлов для переноса: {}. Совпадений с заменой: {}.\n\nЗакройте обе игры. Выбирайте только свою папку — настройки могут содержать команды и пароли. Заменяемые файлы будут сохранены рядом с клиентом.\n\nПеренести?",src.display(),dst.display(),files.len(),replaced),0x134)!=6 {return Ok(());}
    let backup = transfer(&dst,&files)?;
    message(&format!("Перенесено файлов: {}.\nРезервная копия: {}\n\nЗапустите Fluffy client.exe.",files.len(),backup.display()),0x40);
    Ok(())
}
#[no_mangle]
pub extern "C" fn fluffy_import_profile(cfg_only: i32, picker: FolderPicker) -> i32 {
    match run(cfg_only != 0, picker) {Ok(())=>0,Err(e)=>{message(&e.to_string(),0x10);1}}
}

// The menu and the shutdown hook both run on the main thread. A preview
// alone never schedules a copy, including when the client restarts normally.
struct Preview {
    src: PathBuf,
    dst: PathBuf,
    cfg_only: bool,
    files: Files,
    approved: bool,
}

impl Preview {
    fn scan(src: PathBuf, dst: PathBuf, cfg_only: bool) -> io::Result<(Self, String)> {
        let (files, replaced) = plan(&src, &dst, cfg_only)?;
        if files.is_empty() {
            return Err(io::Error::other(format!("Настройки не найдены в {}", src.display())));
        }
        let mut lines = vec![src.display().to_string(), format!("Файлов    {}        С заменой    {}", files.len(), replaced)];
        let configs = files.keys().filter(|p| p.extension().is_some_and(|ext| ext.eq_ignore_ascii_case("cfg"))).count();
        if !cfg_only {
            lines.push(format!("Настройки   {configs}        Ресурсы   {}", files.len()-configs));
        }
        for name in SETTINGS.iter().chain(["FluffyClient/hud_layout.cfg","FluffyClient/voice_muted.cfg"].iter()) {
            let rel = Path::new(name);
            if let Some(origin) = files.get(rel) {
                let label = if origin.file_name() == Some("settings_BestClient.cfg".as_ref()) {
                    "settings_BestClient.cfg  →  settings_FluffyClient.cfg"
                } else {name};
                lines.push(label.to_string());
            }
        }
        let sheets = SHEETS.iter().filter(|name| files.contains_key(Path::new(name))).count();
        if sheets > 0 { lines.push(format!("Спрайты и интерфейс   ({sheets})")); }
        for folder in ASSETS {
            let count = files.keys().filter(|p| p.starts_with(folder)).count();
            if count > 0 { lines.push(format!("{folder}   ({count})")); }
        }
        Ok((Self {src,dst,cfg_only,files,approved:false}, lines.join("\n")))
    }

    fn apply(self) -> io::Result<PathBuf> {
        // Recheck directory links, conflicts and the exact list after shutdown.
        let (current, _) = plan(&self.src, &self.dst, self.cfg_only)?;
        if current != self.files {
            return Err(io::Error::other("Состав файлов изменился. Откройте перенос заново."));
        }
        transfer(&self.dst,&self.files)
    }
}

thread_local! {
    static PREVIEW: std::cell::RefCell<Option<Preview>> = const { std::cell::RefCell::new(None) };
}

// The caller supplies the actual IStorage save location and a writable UTF-8 buffer.
// Return 1 for a selection, 0 for a cancelled folder dialog and -1 for an error.
#[no_mangle]
pub unsafe extern "C" fn fluffy_profile_preview(mode: i32, marker: *const std::ffi::c_char,
                                               out: *mut u8, capacity: usize, picker: FolderPicker) -> i32 {
    let result = (|| -> io::Result<Option<(Preview, String)>> {
        let Some(src) = source_folder(mode, picker)? else {return Ok(None)};
        let name = std::ffi::CStr::from_ptr(marker).to_str().map_err(io::Error::other)?;
        let dst = Path::new(name).parent().ok_or_else(|| io::Error::other("Нет папки настроек"))?;
        Preview::scan(src, std::path::absolute(dst)?, mode == 1).map(Some)
    })();
    let (status, text) = match result {
        Ok(None) => return 0,
        Ok(Some((preview, text))) => { PREVIEW.with(|p| p.replace(Some(preview))); (1, text) },
        Err(e) => { PREVIEW.with(|p| p.replace(None)); (-1, e.to_string()) },
    };
    if text.len() >= capacity { return -1; }
    std::ptr::copy_nonoverlapping(text.as_ptr(), out, text.len());
    *out.add(text.len()) = 0;
    status
}

#[no_mangle]
pub extern "C" fn fluffy_profile_approve() -> bool {
    PREVIEW.with(|p| {
        if let Some(preview) = p.borrow_mut().as_mut() {
            preview.approved = true;
            return true;
        }
        false
    })
}

#[no_mangle]
pub extern "C" fn fluffy_profile_finish() -> bool {
    let Some(preview) = PREVIEW.with(|p| p.take()).filter(|p| p.approved) else {return false};
    let count = preview.files.len();
    let marker = preview.dst.join("fluffy_import_v1.txt");
    match preview.apply() {
        Ok(backup) => {
            let summary = format!("Перенесено файлов    {count}\n{}", backup.display());
            if fs::write(marker, &summary).is_err() {
                message(&format!("{summary}\nНе удалось сохранить отметку о переносе."),0x40);
            }
        },
        Err(e) => {message(&format!("Перенос не выполнен.\n{e}"),0x10);}
    }
    // The distributed client is renamed and the stock DDNet.exe may not exist.
    if let Err(e) = std::env::current_exe().and_then(|exe| std::process::Command::new(exe).spawn()) {
        message(&format!("Запустите Fluffy повторно.\n{e}"),0x10);
    }
    true
}

#[cfg(test)]
mod tests {
    use super::*;
    fn fixture(name: &str) -> (PathBuf,PathBuf,PathBuf) {
        let root = std::env::temp_dir().join(format!("fluffy-{}-{}-{}",name,std::process::id(),SystemTime::now().duration_since(UNIX_EPOCH).unwrap().as_nanos()));
        let src = root.join("Старый клиент/user");
        let dst = root.join("Fluffy Rust/user");
        for rel in ["assets/game/Лиса.png","FluffyClient/animated_gunpacks/Пак/frame_000.png","settings_ddnet.cfg","settings_FluffyClient.cfg","skins/test.png","tclient_profiles.cfg","FluffyClient/configs/Мой.cfg","FluffyClient/hud_layout.cfg","dumps/crash.log","assets/bad.exe","ddnet-server.sqlite","screenshots/test.png"] {
            let path=src.join(rel);
            fs::create_dir_all(path.parent().unwrap()).unwrap();
            fs::write(path,rel.as_bytes()).unwrap();
        }
        fs::create_dir_all(&dst).unwrap();
        fs::write(dst.join("settings_ddnet.cfg"),b"before").unwrap();
        fs::write(dst.join("unrelated"),b"keep").unwrap();
        (root,src,dst)
    }
    #[test]
    fn game_directory_merges_user_data_and_root() {
        let (root,user,dst)=fixture("whole");
        let game=user.parent().unwrap();
        for rel in ["data/skins/test.png","data/skins/new.png","data/audio/voice.wv",
            "data/game.png","data/editor/test.rules","data/assets/bad.dll","data/shader/bad.vert",
            "assets/extras/custom.png","user/downloadedskins/test.png","user/downloadedmaps/one.map",
            "user/maps/mine.map","user/FluffyClient/animated_gunpacks/Пак/cursor_orbit.cfg","user/FluffyClient/backgrounds/bg.png","autoexec.cfg",
            "backup-before-custom/settings_ddnet.cfg","data/particles.png"] {
            let path=game.join(rel);
            fs::create_dir_all(path.parent().unwrap()).unwrap();
            fs::write(path,rel).unwrap();
        }
        let stock=dst.with_file_name("data");
        fs::create_dir_all(&stock).unwrap();
        fs::write(stock.join("particles.png"),"data/particles.png").unwrap();
        fs::write(stock.join("game.png"),"different").unwrap();
        let (preview, text)=Preview::scan(game.to_owned(),dst.clone(),false).unwrap();
        assert!(text.contains("Ресурсы") && text.contains("downloadedmaps"));
        assert!(!preview.files.contains_key(Path::new("particles.png")));
        assert!(plan(dst.parent().unwrap(),&dst,false).is_err());
        preview.apply().unwrap();
        for rel in ["skins/new.png","game.png","assets/extras/custom.png","autoexec.cfg",
            "downloadedmaps/one.map","downloadedskins/test.png","FluffyClient/backgrounds/bg.png",
            "maps/mine.map","FluffyClient/animated_gunpacks/Пак/cursor_orbit.cfg","audio/voice.wv","editor/test.rules"] {assert!(dst.join(rel).is_file(),"{rel}");}
        assert_eq!(fs::read(dst.join("skins/test.png")).unwrap(),b"skins/test.png");
        assert_eq!(fs::read(dst.join("game.png")).unwrap(),b"data/game.png");
        assert!(!dst.join("assets/bad.dll").exists() && !dst.join("shader/bad.vert").exists());
        assert!(!dst.join("backup-before-custom").exists());
        fs::remove_dir_all(root).unwrap();
    }
    #[test]
    fn changed_layer_requires_new_preview() {
        let (root,user,dst)=fixture("priority");
        let game=user.parent().unwrap();
        fs::create_dir_all(game.join("data/skins")).unwrap();
        fs::write(game.join("data/skins/test.png"),"fallback").unwrap();
        let (preview,_)=Preview::scan(game.to_owned(),dst.clone(),false).unwrap();
        fs::remove_file(user.join("skins/test.png")).unwrap();
        assert!(preview.apply().is_err());
        assert!(!dst.join("skins/test.png").exists());
        fs::remove_dir_all(root).unwrap();
    }
    #[test]
    fn legacy_roaming_settings() {
        let (root,src,dst)=fixture("roaming");
        fs::rename(src.join("settings_FluffyClient.cfg"),src.join("settings_BestClient.cfg")).unwrap();
        let (files,_)=plan(&src,&dst,true).unwrap();
        assert!(files.keys().all(|rel| rel.extension().unwrap()=="cfg"));
        assert!(files.contains_key(&PathBuf::from("settings_FluffyClient.cfg")));
        transfer(&dst,&files).unwrap();
        assert_eq!(fs::read(dst.join("settings_FluffyClient.cfg")).unwrap(),fs::read(src.join("settings_BestClient.cfg")).unwrap());
        assert!(!dst.join("assets").exists());
        fs::write(src.join("settings_FluffyClient.cfg"),b"new").unwrap();
        assert_eq!(source_path(&src,Path::new("settings_FluffyClient.cfg")).unwrap(),src.join("settings_FluffyClient.cfg"));
        fs::remove_dir_all(root).unwrap();
    }
    #[test]
    fn preview_and_recheck() {
        let (root,src,dst)=fixture("menu");
        let (preview, text)=Preview::scan(src.clone(),dst.clone(),false).unwrap();
        assert!(text.contains("settings_ddnet.cfg") && text.contains("assets   (1)"));
        assert!(!preview.approved);
        fs::write(src.join("autoexec.cfg"), b"new").unwrap();
        assert!(preview.apply().is_err());
        assert_eq!(fs::read(dst.join("settings_ddnet.cfg")).unwrap(),b"before");
        let (preview, _)=Preview::scan(src,dst.clone(),true).unwrap();
        PREVIEW.with(|p| p.replace(Some(preview)));
        assert!(!fluffy_profile_finish());
        assert!(!fluffy_profile_approve());
        fs::remove_dir_all(root).unwrap();
    }
    #[test]
    fn backup_and_filter() {
        let (root,src,dst)=fixture("profile");
        assert!(plan(&src,&src,false).is_err());
        let (files,replaced)=plan(&src,&dst,false).unwrap();
        assert_eq!((files.len(),replaced),(8,1));
        let backup=transfer(&dst,&files).unwrap();
        for rel in files.keys() {assert_eq!(fs::read(src.join(&rel)).unwrap(),fs::read(dst.join(&rel)).unwrap());}
        assert_eq!(fs::read(backup.join("user/settings_ddnet.cfg")).unwrap(),b"before");
        assert_eq!(fs::read(dst.join("unrelated")).unwrap(),b"keep");
        assert!(!dst.join("assets/bad.exe").exists());
        assert!(!dst.join("ddnet-server.sqlite").exists());
        fs::remove_dir_all(root).unwrap();
    }
    #[test]
    fn locked_destination_restores_prior_files() {
        use std::os::windows::fs::OpenOptionsExt;
        let (root,src,dst)=fixture("rollback");
        let locked=dst.join("settings_FluffyClient.cfg");
        fs::write(&locked,b"locked").unwrap();
        let (files,_)=plan(&src,&dst,false).unwrap();
        let lock=fs::OpenOptions::new().read(true).share_mode(0).open(locked).unwrap();
        assert!(transfer(&dst,&files).is_err());
        drop(lock);
        assert_eq!(fs::read(dst.join("settings_ddnet.cfg")).unwrap(),b"before");
        assert_eq!(fs::read(dst.join("settings_FluffyClient.cfg")).unwrap(),b"locked");
        fs::remove_dir_all(root).unwrap();
    }
}
