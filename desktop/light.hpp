#pragma once
// Translucent surfaces live outside the photo's display/ICC transform.
inline constexpr auto light_style=R"css(
.darkroom .bar {
  background: linear-gradient(168deg, rgba(51,52,55,.87),rgba(30,31,33,.88));
  box-shadow: inset 0 1px rgba(255,255,255,.12);
}
.darkroom.light { color: #202124; background: #deddda; }
.darkroom.light .bar {
  background: linear-gradient(171deg,rgba(255,255,255,.94),rgba(251,250,248,.79) 55%,rgba(240,239,237,.88));
  border-color: rgba(60,78,87,.22); box-shadow: inset 0 1px white,inset 0 -1px rgba(255,255,255,.65);
}
.darkroom.light .side { background: linear-gradient(155deg,#f9f9f8,#f1f1f0 65%,#ebeae9); border-color: #cacac9; }
.darkroom.light .group, .darkroom.light .film-head { border-color: rgba(58,87,98,.16); }
.darkroom.light .foot { background: linear-gradient(to bottom,#f9f8f7,#eaeae9); border-color:#c3c3c2; }
.darkroom.light .filmstrip { background:#e3e2e0; border-color:#cbcbca; }
.darkroom.light .muted, .darkroom.light .smallcaps { color:#5d6066; }
.darkroom.light .heading, .darkroom.light .file, .darkroom.light .caption { color:#222326; }
.darkroom.light .accent { color:#3c4657; }
.darkroom.light separator { background:rgba(53,70,78,.24); }
.darkroom.light button {
  background: linear-gradient(167deg,rgba(255,255,255,.98),rgba(253,253,253,.78) 55%,rgba(241,241,240,.88));
  border-color:rgba(48,70,80,.18); border-top-color:rgba(255,255,255,.91); color:#25262a;
  box-shadow: inset 0 1px white, inset 0 -1px 2px rgba(80,96,104,.06), 0 1px 3px rgba(25,52,64,.1);
}
.darkroom.light button.flat:not(:checked), .darkroom.light windowcontrols button,
.darkroom.light .foot .frame-tools button:not(:checked), .darkroom.light .segments button:not(:checked) {
  background: transparent; border-color: transparent; box-shadow:none; color:#3c3e44;
}
.darkroom.light button:hover { background:#fff; border-color:#a6abb3; }
.darkroom.light button:checked,
.darkroom.light .foot .frame-tools button:checked {
  background:linear-gradient(to bottom,#e6e9ef,#d7dce3); border-color:#8d96a4; color:#232934;
  box-shadow:inset 0 1px white, 0 1px 3px rgba(50,52,55,.13);
}
.darkroom.light .export > button, .darkroom.light button.primary,
.darkroom.light .film-head button.primary {
  background:linear-gradient(to bottom,#414247,#1e1f22); border-color:#25262a; color:#fff;
  box-shadow: inset 0 1px rgba(255,255,255,.38), 0 2px 4px rgba(25,25,29,.20);
}
.darkroom.light .export > button:hover, .darkroom.light button.primary:hover { background:#38393e; color:white; }
.darkroom.light .segments, .darkroom.light .frame-tools {
  background:rgba(50,52,55,.09); border-color:rgba(50,52,55,.09); box-shadow:inset 0 1px 2px rgba(40,60,70,.09);
}
.darkroom.light .segments button:checked {
  background:linear-gradient(to bottom,white,#f9f9f9); border-color:rgba(48,50,55,.14);
  color:#16171a; box-shadow:0 1px 3px rgba(40,65,80,.17), inset 0 1px white;
}
.darkroom.light .segments button.channel1:checked { border-color:#cd4841; }
.darkroom.light .segments button.channel2:checked { border-color:#168559; }
.darkroom.light .segments button.channel3:checked { border-color:#287abd; }
.darkroom.light .segments.channels .channel0 .channel-dot { background:#42454a; }
.darkroom.light button:focus-visible, .darkroom.light scale:focus-visible,
.darkroom.light .color-control:focus-visible { outline-color:#475c7b; }
.darkroom.light button.swatch { border-color:rgba(20,50,57,.25); box-shadow: none; }
.darkroom.light button.swatch.hue0 { background: #ea635f; }
.darkroom.light button.swatch.hue1 { background: #ed984d; }
.darkroom.light button.swatch.hue2 { background: #e8d25b; }
.darkroom.light button.swatch.hue3 { background: #73c37f; }
.darkroom.light button.swatch.hue4 { background: #4ec9c4; }
.darkroom.light button.swatch.hue5 { background: #5f96e6; }
.darkroom.light button.swatch.hue6 { background: #ae81ea; }
.darkroom.light button.swatch.hue7 { background: #e27eb2; }
.darkroom.light .swatch:checked { box-shadow:0 0 0 2px white,0 0 0 4px #2c3138; }
.darkroom.light button.number, .darkroom.light entry.value-entry {
  color:#313338; background:#e5e5e5; border-color:rgba(40,70,80,.10); box-shadow:none;
}
.darkroom.light entry.value-entry.changed, .darkroom.light button.number.changed { color:#293548; background:#d9dfe7; }
.darkroom.light entry.value-entry:focus-within { background:white; border-color:#68798e; }
.darkroom.light entry.value-entry.invalid { color:#923b33; background:#fce7e1; border-color:#b03d31; }
.darkroom.light scale.slider slider { background:white; border-color:#777c84; box-shadow:0 1px 3px rgba(23,51,64,.25); }
.darkroom.light scale.slider slider:hover { background:#f4f6f9; border-color:#495669; }
.darkroom.light scale.exposure trough, .darkroom.light scale.contrast trough,
.darkroom.light scale.highlights trough, .darkroom.light scale.shadows trough,
.darkroom.light scale.whites trough, .darkroom.light scale.blacks trough {
  background:linear-gradient(to right,#38393c,#929499,#caccce);
}
.darkroom.light .segments button.adjusted { box-shadow: inset 0 -2px #45546a; }
.darkroom.light button.tile, .darkroom.light button.look-card { background:#f8f8f8; color:#303136; }
.darkroom.light button.look-card:checked, .darkroom.light button.tile.selected { background:#e0e3e9; border-color:#4d5663; color:#1a212e; }
.darkroom.light .look-tabs button:not(:checked), .darkroom.light .look-tabs button:checked {
  background:transparent; box-shadow:none; border-color:#cdced1; color:#545860;
}
.darkroom.light .look-tabs button:checked { border-color:#333e50; color:#222630; }
.darkroom.light .look-frame, .darkroom.light button.thumb { background:#f1f1f0; color:#30333a; }
.darkroom.light button.thumb:checked, .darkroom.light button.thumb.selected {
  border-color:#292b30; background:#fafaf9; color:#17181b; box-shadow:inset 0 0 0 2px white;
}
.darkroom.light .notice:not(.error), .darkroom.light .glass-tools {
  background:linear-gradient(168deg,rgba(255,255,255,.97),rgba(250,250,249,.82) 60%,rgba(234,233,231,.92));
  border-color:rgba(255,255,255,.95); color:#212225;
  box-shadow:inset 1px 1px white,inset 0 -1px rgba(255,255,255,.6),0 3px 9px rgba(40,65,77,.22);
}
.darkroom.light .glass-tools button { text-shadow:none; -gtk-icon-shadow:none; }
.darkroom.light .glass-tools button:not(:hover) { color:#222327; background:transparent; border-color:transparent; box-shadow:none; }
.darkroom.light .glass-tools separator { background:rgba(36,37,40,.25); }
.darkroom.light popover contents { background:#f6f6f5; color:#232428; }
.darkroom .cancel-stroke {
  color:#fff; background:#8f3e37; font-weight:600;
  box-shadow:inset 0 1px rgba(255,255,255,.3);
}
)css";
