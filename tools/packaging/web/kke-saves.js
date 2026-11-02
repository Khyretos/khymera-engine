// Keeps what a web game writes (settings.json, save slots, replays, the
// character creator's files) in the browser's IndexedDB, so it is still
// there the next time the page opens (docs/WEB.md "Saves in the browser").
//
// The engine writes files where it does on a PC; in a browser those live
// in memory and are gone with the tab. This puts every file the game wrote
// or changed into IndexedDB a moment later (and when the tab is hidden or
// closed), and writes them back before main() the next time. The engine
// needs nothing for it. It watches the whole file system rather than a
// save folder, because games save in several places (next to the game,
// SDL's preference folder).
//
// Saves stay in this browser on this device, for this page's address: a
// player who clears the site's data loses them, as the page says nowhere
// else. Cloud saves (docs/SAVING.md) are the way to carry them further.
window.kkeSaves = (() => {
  const SKIP = new Set(['/dev', '/proc', '/tmp']); // not files a game keeps
  const STORE = 'files';
  const EVERY_MS = 2000;
  let FS = null;
  let db = null;
  let baseline = 0;          // files changed after this were written by the game
  const known = new Map();   // path -> modification time of the copy in IndexedDB
  const ignored = new Set(); // files the page wrote itself (the late fonts)
  let busy = false;

  const mtimeOf = (stat) => +stat.mtime;
  const request = (r) => new Promise((resolve, reject) => { r.onsuccess = () => resolve(r.result); r.onerror = () => reject(r.error); });

  function openDb(game) {
    const r = indexedDB.open('kke-' + game, 1);
    r.onupgradeneeded = () => r.result.createObjectStore(STORE, { keyPath: 'path' });
    return request(r);
  }

  function walk(dir, out) {
    for (const name of FS.readdir(dir)) {
      if (name === '.' || name === '..') continue;
      const path = (dir === '/' ? '' : dir) + '/' + name;
      if (SKIP.has(path)) continue;
      let stat;
      try { stat = FS.lstat(path); } catch (e) { continue; }
      if (FS.isDir(stat.mode)) walk(path, out);
      else if (FS.isFile(stat.mode)) out.set(path, mtimeOf(stat));
    }
    return out;
  }

  async function restore(game) {
    db = await openDb(game);
    const records = await request(db.transaction(STORE).objectStore(STORE).getAll());
    for (const record of records) {
      const parent = record.path.substring(0, record.path.lastIndexOf('/'));
      if (parent) FS.mkdirTree(parent);
      FS.writeFile(record.path, record.data);
      known.set(record.path, mtimeOf(FS.stat(record.path)));
    }
    if (records.length) console.log(`[saves] ${records.length} file(s) back from this browser's storage`);
  }

  // Puts what changed since the last time into IndexedDB. Cheap when nothing
  // did: a walk over the file system's names and times (~1000 files).
  function sync() {
    if (!db || busy) return;
    const now = walk('/', new Map());
    const changed = [];
    for (const [path, mtime] of now) {
      if (ignored.has(path)) continue;
      const saved = known.get(path);
      if (saved === undefined ? mtime > baseline : mtime !== saved) changed.push([path, mtime]);
    }
    const removed = [...known.keys()].filter((path) => !now.has(path));
    if (!changed.length && !removed.length) return;
    busy = true;
    const tx = db.transaction(STORE, 'readwrite');
    const store = tx.objectStore(STORE);
    for (const [path, mtime] of changed) {
      store.put({ path, data: FS.readFile(path) });
      known.set(path, mtime);
    }
    for (const path of removed) {
      store.delete(path);
      known.delete(path);
    }
    tx.oncomplete = () => { busy = false; };
    tx.onerror = tx.onabort = () => {
      busy = false;
      console.warn('[saves] the browser refused to keep the game\'s files: ' + tx.error);
      for (const [path] of changed) known.delete(path); // try again next time
    };
  }

  return {
    // Before main(): the saved files go back where the game wrote them,
    // after the game's own files are unpacked (so a saved settings.json wins).
    attach(Module, game) {
      if (typeof indexedDB === 'undefined') return;
      Module.preRun = [].concat(Module.preRun || [], () => {
        FS = Module.FS;
        Module.addRunDependency('kke-saves');
        restore(game)
          .catch((e) => console.warn('[saves] nothing kept in this browser (' + e + '): the game starts fresh'))
          .finally(() => {
            baseline = Date.now();
            Module.removeRunDependency('kke-saves');
            setInterval(sync, EVERY_MS);
            document.addEventListener('visibilitychange', () => { if (document.hidden) sync(); });
            window.addEventListener('pagehide', sync);
          });
      });
    },
    // A file the page itself wrote, not the game: never kept.
    ignore(path) { ignored.add(path); },
    sync,
  };
})();
