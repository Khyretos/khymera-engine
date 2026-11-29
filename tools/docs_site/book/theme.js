// The reader's light or dark choice (here or on the website's pages), set before the page draws; with none made,
// the style follows the system.
(function () {
  try {
    var t = localStorage.getItem('khy-manual-theme') || localStorage.getItem('theme');
    if (t === 'light' || t === 'dark') document.documentElement.dataset.theme = t;
  } catch (e) { /* private window: the system's */ }
})();
