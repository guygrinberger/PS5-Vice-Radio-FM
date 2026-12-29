// Checks web/index.html: JS syntax parses cleanly, version meta matches, and all I18N language tables
// have consistent keys and non-empty translations.
"use strict";
const fs = require("fs"), path = require("path"), vm = require("vm");
const html = fs.readFileSync(path.join(__dirname, "..", "web", "index.html"), "utf8");
const errors = [];
const fail = (m) => errors.push(m);

if (!/<meta\s+name="vice-radio-version"\s+content="\d+\.\d+\.\d+"/.test(html)) {
  fail("missing <meta name=\"vice-radio-version\" content=\"x.y.z\">");
}

const scriptMatch = /<script>([\s\S]*?)<\/script>/.exec(html);
if (!scriptMatch) {
  fail("missing <script> block in web/index.html");
} else {
  const script = scriptMatch[1];
  try {
    new vm.Script(script);
  } catch (e) {
    fail("web/index.html script syntax error: " + e.message);
  }
  const start = script.indexOf("const I18N = {");
  const end = script.indexOf("\n  const REGION_MAP", start);
  if (start < 0 || end < 0) {
    fail("could not locate I18N table in web/index.html");
  } else {
    const box = {};
    try {
      vm.runInNewContext(script.slice(start, end) + "\nthis.I18N = I18N;", box);
    } catch (e) {
      fail("failed to evaluate I18N table: " + e.message);
    }
    const I18N = box.I18N || {};
    const langs = Object.keys(I18N);
    if (!I18N.en) fail("I18N.en missing");
    else {
      const enKeys = Object.keys(I18N.en);
      for (const l of langs) {
        if (!I18N[l].name) fail(`${l}: missing display name`);
        for (const k of enKeys) {
          if (typeof I18N[l][k] !== "string" || !I18N[l][k].trim()) {
            fail(`${l}: missing or empty translation for "${k}"`);
          }
        }
      }
      if (!errors.length) {
        console.log(`i18n ok: JS syntax valid, ${enKeys.length} keys across ${langs.length} languages (${langs.join(", ")})`);
      }
    }
  }
}

if (errors.length) {
  console.error(errors.join("\n") + "\n" + errors.length + " problems");
  process.exit(1);
}
