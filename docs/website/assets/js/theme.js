// Light or dark, set before the page draws: what the visitor chose, else what their system prefers, followed
// while they have not chosen. Loaded in <head> as its own file, so the pages need no inline script.
(function () {
  "use strict";
  var system = window.matchMedia("(prefers-color-scheme: light)");
  var chosen = null;
  try { chosen = localStorage.getItem("theme"); } catch (e) { /* private mode: not remembered */ }
  function dark() { return chosen === "dark" || (chosen !== "light" && !system.matches); }
  function apply() {
    var on = dark();
    document.documentElement.classList.toggle("dark", on);
    var meta = document.querySelector('meta[name="theme-color"]');
    if (meta) meta.content = on ? "#0A0A0A" : "#FFFFFF";
    var button = document.querySelector(".theme-switch");
    if (button) button.setAttribute("aria-label", on ? "Switch to the light theme" : "Switch to the dark theme");
  }
  apply();
  if (system.addEventListener) system.addEventListener("change", apply);
  document.addEventListener("DOMContentLoaded", apply);
  window.khTheme = {
    flip: function () {
      chosen = dark() ? "light" : "dark";
      try { localStorage.setItem("theme", chosen); } catch (e) { /* not remembered */ }
      apply();
    }
  };
})();
