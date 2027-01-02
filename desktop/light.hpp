#pragma once
// Translucent surfaces live outside the photo's display/ICC transform.
inline constexpr auto light_style=R"css(
.darkroom .bar {
  background: linear-gradient(168deg, rgba(48,55,60,.87),rgba(25,29,33,.88));
  box-shadow: inset 0 1px rgba(255,255,255,.12);
}
.darkroom.light { color: #202d32; background: #e2e5e7; }
.darkroom.light .bar {
  background: linear-gradient(171deg,rgba(255,255,255,.94),rgba(247,253,255,.79) 55%,rgba(236,248,250,.88));
  border-color: rgba(60,78,87,.22); box-shadow: inset 0 1px white,inset 0 -1px rgba(255,255,255,.65);
}
.darkroom.light .side { background: linear-gradient(155deg,#f9fbfc,#edf3f5 65%,#e6edf0); border-color: #c4cdd1; }
.darkroom.light .group, .darkroom.light .film-head { border-color: rgba(58,87,98,.16); }
.darkroom.light .foot { background: linear-gradient(to bottom,#f7fafb,#e9eff1); border-color:#c3ced3; }
.darkroom.light .filmstrip { background:#dbe3e6; border-color:#c8d1d5; }
.darkroom.light .muted, .darkroom.light .smallcaps { color:#52656c; }
.darkroom.light .heading, .darkroom.light .file, .darkroom.light .caption { color:#25353b; }
.darkroom.light .accent { color:#10634e; }
.darkroom.light separator { background:rgba(53,70,78,.24); }
.darkroom.light button {
  background: linear-gradient(167deg,rgba(255,255,255,.98),rgba(252,255,255,.78) 55%,rgba(236,243,245,.88));
  border-color:rgba(48,70,80,.18); border-top-color:rgba(255,255,255,.91); color:#213239;
  box-shadow: inset 0 1px white, inset 0 -1px 2px rgba(80,96,104,.06), 0 1px 3px rgba(25,52,64,.1);
}
.darkroom.light button.flat:not(:checked), .darkroom.light windowcontrols button,
.darkroom.light .foot .frame-tools button:not(:checked), .darkroom.light .segments button:not(:checked) {
  background: transparent; border-color: transparent; box-shadow:none; color:#374b53;
}
.darkroom.light button:hover { background:#fff; border-color:#96b2ae; }
.darkroom.light button:checked,
.darkroom.light .foot .frame-tools button:checked {
  background:linear-gradient(to bottom,#e4faf2,#c9ede0); border-color:#659f90; color:#0d5948;
  box-shadow:inset 0 1px white, 0 1px 3px rgba(40,75,72,.13);
}
.darkroom.light .export > button, .darkroom.light button.primary,
.darkroom.light .film-head button.primary {
  background:linear-gradient(to bottom,#20886f,#09604f); border-color:#0a6655; color:#fff;
  box-shadow: inset 0 1px rgba(255,255,255,.38), 0 2px 4px rgba(10,69,56,.20);
}
.darkroom.light .export > button:hover, .darkroom.light button.primary:hover { background:#0a6c58; color:white; }
.darkroom.light .segments, .darkroom.light .frame-tools {
  background:rgba(60,84,97,.09); border-color:rgba(60,84,97,.09); box-shadow:inset 0 1px 2px rgba(40,60,70,.09);
}
.darkroom.light .segments button:checked {
  background:linear-gradient(to bottom,white,#f7fdfb); border-color:rgba(40,82,74,.14);
  color:#095845; box-shadow:0 1px 3px rgba(40,65,80,.17), inset 0 1px white;
}
.darkroom.light .segments button.channel1:checked { border-color:#cd4841; }
.darkroom.light .segments button.channel2:checked { border-color:#168559; }
.darkroom.light .segments button.channel3:checked { border-color:#287abd; }
.darkroom.light .segments.channels .channel0 .channel-dot { background:#445963; }
.darkroom.light button:focus-visible, .darkroom.light scale:focus-visible,
.darkroom.light .color-control:focus-visible { outline-color:#177e69; }
.darkroom.light button.swatch { border-color:rgba(20,50,57,.25); box-shadow: none; }
.darkroom.light button.swatch.hue0 { background: #ea635f; }
.darkroom.light button.swatch.hue1 { background: #ed984d; }
.darkroom.light button.swatch.hue2 { background: #e8d25b; }
.darkroom.light button.swatch.hue3 { background: #73c37f; }
.darkroom.light button.swatch.hue4 { background: #4ec9c4; }
.darkroom.light button.swatch.hue5 { background: #5f96e6; }
.darkroom.light button.swatch.hue6 { background: #ae81ea; }
.darkroom.light button.swatch.hue7 { background: #e27eb2; }
.darkroom.light .swatch:checked { box-shadow:0 0 0 2px white,0 0 0 4px #183b37; }
.darkroom.light button.number, .darkroom.light entry.value-entry {
  color:#33464d; background:#e2eaed; border-color:rgba(40,70,80,.10); box-shadow:none;
}
.darkroom.light entry.value-entry.changed, .darkroom.light button.number.changed { color:#0a5c47; background:#d6eee6; }
.darkroom.light entry.value-entry:focus-within { background:white; border-color:#20846b; }
.darkroom.light entry.value-entry.invalid { color:#923b33; background:#fce7e1; border-color:#b03d31; }
.darkroom.light scale.slider slider { background:white; border-color:#73868d; box-shadow:0 1px 3px rgba(23,51,64,.25); }
.darkroom.light scale.slider slider:hover { background:#e7fff8; border-color:#0a7662; }
.darkroom.light scale.exposure trough, .darkroom.light scale.contrast trough,
.darkroom.light scale.highlights trough, .darkroom.light scale.shadows trough,
.darkroom.light scale.whites trough, .darkroom.light scale.blacks trough {
  background:linear-gradient(to right,#33414a,#899ba4,#c5d0d5);
}
.darkroom.light .segments button.adjusted { box-shadow: inset 0 -2px #12715e; }
.darkroom.light button.tile, .darkroom.light button.look-card { background:#f8fbfc; color:#32434b; }
.darkroom.light button.look-card:checked, .darkroom.light button.tile.selected { background:#d2eee6; border-color:#1b826b; color:#105140; }
.darkroom.light .look-tabs button:not(:checked), .darkroom.light .look-tabs button:checked {
  background:transparent; box-shadow:none; border-color:#cbd5d9; color:#495d65;
}
.darkroom.light .look-tabs button:checked { border-color:#167560; color:#115947; }
.darkroom.light .look-frame, .darkroom.light button.thumb { background:#edf1f3; color:#30474f; }
.darkroom.light button.thumb:checked, .darkroom.light button.thumb.selected {
  border-color:#0d7763; background:#effef7; color:#193d36; box-shadow:inset 0 0 0 2px white;
}
.darkroom.light .notice:not(.error), .darkroom.light .glass-tools {
  background:linear-gradient(168deg,rgba(255,255,255,.97),rgba(245,250,251,.82) 60%,rgba(226,237,241,.92));
  border-color:rgba(255,255,255,.95); color:#193039;
  box-shadow:inset 1px 1px white,inset 0 -1px rgba(255,255,255,.6),0 3px 9px rgba(40,65,77,.22);
}
.darkroom.light .glass-tools button { text-shadow:none; -gtk-icon-shadow:none; }
.darkroom.light .glass-tools button:not(:hover) { color:#173634; background:transparent; border-color:transparent; box-shadow:none; }
.darkroom.light .glass-tools separator { background:rgba(30,62,66,.25); }
.darkroom.light popover contents { background:#f4f8f9; color:#20333b; }
.darkroom .cancel-stroke {
  color:#fff; background:#8f3e37; font-weight:600;
  box-shadow:inset 0 1px rgba(255,255,255,.3);
}
)css";
