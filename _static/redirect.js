// A short address (page/) goes on to the page (page.html), keeping the part after #.
location.replace(document.currentScript.dataset.to + location.hash);
