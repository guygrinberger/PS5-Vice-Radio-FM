// Genres and Worldwide Countries for Vice Radio FM's World Web Radio browser (in-game menu & web UI).
#pragma once

static const char *const RADIO_GENRES[16] = {
    "techno", "house", "trance", "drum and bass", "electronic", "ambient", "chillout", "rock",
    "metal", "pop", "hip hop", "jazz", "classical", "80s", "90s", "news"
};

/* 48 countries covering all world regions for instant in-game menu browsing; the web UI additionally loads
   the live full 200+ country list from radio-browser.info (/api/radio/countries). */
#define RADIO_COUNTRIES 48
static const char *const RADIO_COUNTRY[RADIO_COUNTRIES][2] = {
    { "",   "All countries" },
    { "US", "United States" }, { "GB", "United Kingdom" }, { "IL", "Israel" },         { "DE", "Germany" },
    { "FR", "France" },        { "ES", "Spain" },          { "IT", "Italy" },          { "NL", "Netherlands" },
    { "BR", "Brazil" },        { "JP", "Japan" },          { "CA", "Canada" },         { "AU", "Australia" },
    { "MX", "Mexico" },        { "AR", "Argentina" },      { "PL", "Poland" },         { "UA", "Ukraine" },
    { "TR", "Turkey" },        { "GR", "Greece" },         { "SE", "Sweden" },         { "NO", "Norway" },
    { "CH", "Switzerland" },   { "AT", "Austria" },        { "BE", "Belgium" },        { "PT", "Portugal" },
    { "IE", "Ireland" },       { "KR", "South Korea" },    { "IN", "India" },          { "ZA", "South Africa" },
    { "AE", "UAE" },           { "EG", "Egypt" },          { "MA", "Morocco" },        { "NG", "Nigeria" },
    { "CO", "Colombia" },      { "CL", "Chile" },          { "PE", "Peru" },           { "CZ", "Czechia" },
    { "RO", "Romania" },       { "HU", "Hungary" },        { "FI", "Finland" },        { "DK", "Denmark" },
    { "NZ", "New Zealand" },   { "SG", "Singapore" },      { "TH", "Thailand" },       { "PH", "Philippines" },
    { "ID", "Indonesia" },     { "VN", "Vietnam" },        { "JM", "Jamaica" }
};
