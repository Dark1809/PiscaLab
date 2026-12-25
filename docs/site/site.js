// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.
(function () {
  "use strict";
  var KEY = "piscalab-language";
  var PAGES = { pt: "index.html", en: "en.html", zh: "zh-TW.html" };

  function saved() { try { return localStorage.getItem(KEY); } catch (e) { return null; } }
  function save(language) { try { localStorage.setItem(KEY, language); } catch (e) { /* private window */ } }

  // The first language of the browser that has a page; Portuguese otherwise.
  function preferred() {
    var list = navigator.languages && navigator.languages.length ? navigator.languages : [navigator.language || "pt"];
    for (var i = 0; i < list.length; i++) {
      var language = list[i].slice(0, 2).toLowerCase();
      if (PAGES[language]) return language;
    }
    return "pt";
  }

  // Only the main address chooses by itself. A link to en.html stays there.
  if (document.documentElement.hasAttribute("data-choose")) {
    var chosen = saved();
    if (!PAGES[chosen]) chosen = preferred();
    if (chosen !== "pt") { location.replace(PAGES[chosen] + location.hash); return; }
  }

  document.addEventListener("DOMContentLoaded", function () {
    document.querySelectorAll("nav [data-language]").forEach(function (a) {
      a.addEventListener("click", function () { save(a.getAttribute("data-language")); });
    });
    // On GitHub Pages the address says which repository this is:
    // https://<owner>.github.io/<repository>/
    var owner = /^([^.]+)\.github\.io$/i.exec(location.hostname);
    var folder = location.pathname.split("/")[1];
    if (!owner || !folder || /\.html$/.test(folder)) return;
    var base = "https://github.com/" + owner[1] + "/" + folder;
    document.querySelectorAll("[data-repo]").forEach(function (a) { a.href = base + a.getAttribute("data-repo"); });
  });
})();
