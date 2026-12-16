#!/bin/sh
# Copies the station list the web page is built from (../src/data/receivers.json)
# into data/receivers.json, adding "where" (city, country name) per receiver.
# Country names come from Node's Intl so they match the web page exactly.
set -e
cd "$(dirname "$0")/.."
node -e '
const fs = require("fs");
const R = JSON.parse(fs.readFileSync("../src/data/receivers.json", "utf8"));
const CN = new Intl.DisplayNames(["en"], {type: "region"}), SHORT = {US: "USA", GB: "UK"};
for (const r of R) r.where = r.place.split(",")[0] + ", " + (SHORT[r.cc] || CN.of(r.cc));
fs.writeFileSync("data/receivers.json", JSON.stringify(R));
console.log(R.length + " receivers");
'
