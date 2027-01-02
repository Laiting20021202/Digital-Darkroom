#pragma once

constexpr auto theme = R"css(
window.darkroom { background: #121416; color: #edf0f2; font: 14px "Noto Sans CJK TC", sans-serif; }
.darkroom button.tile {border-radius:10px;padding:8px;background:#23282c;}
.darkroom button.tile.selected {border:1px solid #94edcf;background:#243e37;}
.darkroom .bar { background: linear-gradient(to bottom, #282c30, #202327); border-bottom: 1px solid #383e42; padding: 10px 8px; }
.darkroom .brand { font-size: 17px; font-weight: 700; letter-spacing: 1px; }
.darkroom .muted { color: #adb7be; font-size: 12px; }
.darkroom .file { color: #e0e5e8; font-size: 13px; font-weight: 500; }
.darkroom .film-tag { color: #fff3c5; background: rgba(12,14,16,.8); padding: 1px 4px; border-radius: 5px; font-size: 11px; }
.darkroom .foot { padding: 5px 16px; background: #1b1e21; border-top: 1px solid #33383c; }
.darkroom button {
  color: #f0f4f6; background: linear-gradient(to bottom, rgba(255,255,255,.115), rgba(255,255,255,.06));
  border: 1px solid rgba(255,255,255,.12); border-top-color: rgba(255,255,255,.23);
  border-radius: 22px; padding: 6px 13px; min-height: 22px; min-width: 14px;
  box-shadow: inset 0 -1px rgba(255,255,255,.03), 0 2px 4px rgba(0,0,0,.13);
  text-shadow: none; font-weight: 500; transition: background-color 120ms, box-shadow 120ms;
}
.darkroom button.flat, .darkroom windowcontrols button {
  background: transparent; padding: 5px 8px; border-color: transparent; box-shadow: none;
}
.darkroom windowcontrols button { min-width: 22px; padding: 4px; }
.darkroom button:hover { background-color: rgba(255,255,255,.1); }
.darkroom button:active { background-color: rgba(255,255,255,.2); }
.darkroom button:checked {
  color: #bbffe7; background: rgba(122,231,196,.15); border-color: rgba(142,237,203,.42);
  box-shadow: inset 0 1px rgba(255,255,255,.12);
}
.darkroom button:focus-visible, .darkroom scale:focus-visible, .darkroom .color-control:focus-visible {
  outline: 2px solid #bcfce6; outline-offset: 1px;
}
.darkroom button:disabled { opacity: .42; }
.darkroom .export > button, .darkroom button.primary {
  background: linear-gradient(to bottom, #bdf8e2, #89dfc1); color: #102f26; font-weight: 700;
  padding: 6px 16px; border-color: #acf2da; border-top-color: #ebfff8;
  box-shadow: 0 2px 5px rgba(0,0,0,.22), inset 0 -1px rgba(35,118,94,.22);
}
.darkroom .export > button:hover, .darkroom button.primary:hover { background: #c4f7e4; }
.darkroom .export > button:active, .darkroom button.primary:active { background: #87d8bc; }
.darkroom .side { background: #202326; border-left: 1px solid #34393c; }
.darkroom .heading { font-size: 14px; font-weight: 700; color: #f4f6f7; }
.darkroom .accent { color: #a6eed3; }
.darkroom .smallcaps { font-size: 11px; font-weight: 600; color: #b1bac0; letter-spacing: 1.1px; }
.darkroom .group { padding: 12px 15px 10px; border-bottom: 1px solid #353a3f; }
.darkroom button.number {
  padding: 1px 5px; min-height: 19px; min-width: 43px; font-size: 12px;
  font-weight: 500; color: #d9e1e6; background: #2c3136; border-color: transparent;
  border-radius: 6px; box-shadow: none; font-feature-settings: "tnum";
}
.darkroom button.number.numeric-action { min-width: 26px; }
.darkroom button.number.changed { color: #baf9e4; background: #25443d; }
.darkroom button.number:hover { border-color: #6a807a; }
.darkroom entry.value-entry {
  padding: 0 4px; min-height: 21px; min-width: 44px; font-size: 12px;
  color: #e0e7eb; background: #2c3136; border: 1px solid transparent;
  border-radius: 6px; box-shadow: none; font-feature-settings: "tnum";
}
.darkroom entry.value-entry.changed { color: #baf9e4; background: #25443d; }
.darkroom entry.value-entry:hover { border-color: #6a807a; }
.darkroom entry.value-entry:focus-within { border-color: #a6eed3; background: #16191c; }
.darkroom entry.value-entry.invalid { border-color: #ff897c; background: #472525; }
.darkroom button.compact { font-size: 13px; padding: 3px 8px; min-height: 20px; }
.darkroom .caption { font-size: 13px; color: #dce2e6; }
.darkroom .slider { margin: 0; padding: 7px 6px; }
.darkroom scale.slider:focus-visible { outline-offset: -1px; border-radius: 5px; }
.darkroom scale.fine-tune slider { background: #a6eed3; box-shadow: 0 0 0 4px rgba(166,238,211,.24); }
.darkroom scale trough { min-height: 3px; background: #616970; border: none; border-radius: 2px; box-shadow: none; }
.darkroom scale highlight { margin: 0; min-height: 3px; background: transparent; border: none; box-shadow: none; }
.darkroom scale.exposure trough, .darkroom scale.contrast trough,
.darkroom scale.highlights trough, .darkroom scale.shadows trough,
.darkroom scale.whites trough, .darkroom scale.blacks trough { background: linear-gradient(to right, #454c54, #929aa0, #e0e5e7); }
.darkroom scale.temperature trough { background: linear-gradient(to right,#499fe6,#c4d1d4,#ffbe4d); }
.darkroom scale.tint trough { background: linear-gradient(to right,#54ba82,#b0b9bd,#d583c9); }
.darkroom scale.vibrance trough { background: linear-gradient(to right,#797c87,#96ae9d,#71debb); }
.darkroom scale.saturation trough { background: linear-gradient(to right,#81888e,#df8f89,#e3bb63,#5ac88b,#51b1d6,#b182d1); }
.darkroom scale.spectrum trough { background: linear-gradient(to right,#ef625f,#e8d25b,#73c37f,#4ec9c4,#5f96e6,#e27eb2,#ef625f); }
.darkroom scale.hue-shift.band0 trough { background: linear-gradient(to right,#e27eb2,#ea635f,#ed984d); }
.darkroom scale.hue-shift.band1 trough { background: linear-gradient(to right,#ea635f,#ed984d,#e8d25b); }
.darkroom scale.hue-shift.band2 trough { background: linear-gradient(to right,#ed984d,#e8d25b,#b3d566); }
.darkroom scale.hue-shift.band3 trough { background: linear-gradient(to right,#b3d566,#73c37f,#4ec99f); }
.darkroom scale.hue-shift.band4 trough { background: linear-gradient(to right,#4ec99f,#4ec9c4,#58afe8); }
.darkroom scale.hue-shift.band5 trough { background: linear-gradient(to right,#58afe8,#5f96e6,#ae81ea); }
.darkroom scale.hue-shift.band6 trough { background: linear-gradient(to right,#5f96e6,#ae81ea,#cf72d3); }
.darkroom scale.hue-shift.band7 trough { background: linear-gradient(to right,#cf72d3,#e27eb2,#ea635f); }
.darkroom scale.chroma.band0 trough { background: linear-gradient(to right,#81888e,#ea635f); }
.darkroom scale.chroma.band1 trough { background: linear-gradient(to right,#81888e,#ed984d); }
.darkroom scale.chroma.band2 trough { background: linear-gradient(to right,#81888e,#e8d25b); }
.darkroom scale.chroma.band3 trough { background: linear-gradient(to right,#81888e,#73c37f); }
.darkroom scale.chroma.band4 trough { background: linear-gradient(to right,#81888e,#4ec9c4); }
.darkroom scale.chroma.band5 trough { background: linear-gradient(to right,#81888e,#5f96e6); }
.darkroom scale.chroma.band6 trough { background: linear-gradient(to right,#81888e,#ae81ea); }
.darkroom scale.chroma.band7 trough { background: linear-gradient(to right,#81888e,#e27eb2); }
.darkroom scale slider {
  min-width: 12px; min-height: 12px; margin: -6px; background: #eef2f4; border: 1px solid #1b1e21;
  border-radius: 50%; box-shadow: 0 1px 3px rgba(0,0,0,.4); transition: box-shadow 110ms;
}
.darkroom scale slider:hover, .darkroom scale slider:active { background: #b2f5dd; box-shadow: 0 0 0 4px rgba(166,238,211,.18); }
.darkroom .chart { background: #171a1d; border-radius: 6px; }
.darkroom .notice, .darkroom .glass-tools {
  background: linear-gradient(165deg, rgba(62,70,76,.87), rgba(25,30,35,.78) 55%, rgba(44,52,57,.82));
  border: 1px solid rgba(255,255,255,.24); border-top-color: rgba(255,255,255,.48);
  border-bottom-color: rgba(255,255,255,.32); border-radius: 22px;
  box-shadow: inset 0 1px 2px rgba(255,255,255,.12), inset 0 -1px 2px rgba(255,255,255,.075),
              0 3px 9px rgba(0,0,0,.27);
}
.darkroom .notice { color: #f1fff9; padding: 8px 17px; margin: 12px; border-radius: 16px; }
.darkroom .notice.error { background: #643730; color: #fff2ed; }
.darkroom .glass-tools {
  padding: 4px; margin-bottom: 12px;
  background: linear-gradient(162deg, rgba(120,133,145,.56), rgba(48,57,66,.48) 21%,
              rgba(18,24,29,.43) 52%, rgba(44,52,61,.49) 84%, rgba(103,115,127,.53));
  border-top-color: rgba(255,255,255,.62); border-bottom-color: rgba(255,255,255,.4);
  box-shadow: inset 1px 1px 2px rgba(255,255,255,.18), inset -1px -1px 2px rgba(255,255,255,.11),
              0 2px 5px rgba(0,0,0,.32), 0 5px 12px rgba(0,0,0,.16);
}
.darkroom .glass-tools button, .darkroom .segments button {
  padding: 4px 11px; min-height: 22px; font-size: 13px; color: #e4e9ed;
  border-radius: 18px; border-color: transparent; background: transparent; box-shadow: none;
}
.darkroom .glass-tools button {
  color: #fff; text-shadow: 0 1px 2px rgba(0,0,0,.52); -gtk-icon-shadow: 0 1px 2px rgba(0,0,0,.45);
}
.darkroom .glass-tools separator { margin: 6px 0; background: rgba(255,255,255,.25); }
.darkroom .glass-tools button:hover, .darkroom .segments button:hover { background: rgba(255,255,255,.12); }
.darkroom .glass-tools button:checked, .darkroom .segments button:checked {
  font-weight: 700; color: white; border-color: rgba(255,255,255,.17); border-top-color: rgba(255,255,255,.33);
  background: linear-gradient(to bottom, rgba(255,255,255,.2), rgba(255,255,255,.11));
  box-shadow: 0 1px 4px rgba(0,0,0,.18), inset 0 -1px rgba(255,255,255,.08);
}
.darkroom .glass-tools button:active, .darkroom .segments button:active { background: rgba(255,255,255,.25); }
.darkroom .glass-tools button.primary { color: #142e26; background: #a6eed3; }
.darkroom .glass-tools button.primary:hover { background: #c4f7e4; }
.darkroom .segments {
  background: #171a1d; border: 1px solid rgba(255,255,255,.075); border-radius: 20px;
  padding: 3px; box-shadow: inset 0 1px 3px rgba(0,0,0,.25);
}
.darkroom .segments button { min-height: 19px; padding: 4px 5px; font-size: 13px; }
.darkroom .segments.channels button { padding: 3px 2px; border-width: 2px; }
.darkroom .segments.channels button:checked { background: #34393e; }
.darkroom .segments button.adjusted { box-shadow: inset 0 -2px #b2d2c5; }
.darkroom .channel-dot { min-width: 10px; min-height: 10px; border-radius: 5px; }
.darkroom .channel0 .channel-dot { background: #e0edf2; }
.darkroom .channel1 .channel-dot { background: #ff6b63; }
.darkroom .channel2 .channel-dot { background: #5ee69c; }
.darkroom .channel3 .channel-dot { background: #63b3ff; }
.darkroom .channel4 .channel-dot { background: linear-gradient(to right,#f1f4f6 50%,#747e86 50%); }
.darkroom .segments button.channel0:checked { border-color: #e0edf2; }
.darkroom .segments button.channel1:checked { border-color: #ff6b63; }
.darkroom .segments button.channel2:checked { border-color: #5ee69c; }
.darkroom .segments button.channel3:checked { border-color: #63b3ff; }
.darkroom .segments button.channel4:checked { border-color: #fff; }
.darkroom .swatch {
  min-height: 16px; min-width: 16px; padding: 1px; border: 1px solid rgba(255,255,255,.17);
  box-shadow: none; border-radius: 50%;
}
.darkroom .swatch.hue0 { background: #ea635f; }
.darkroom .swatch.hue1 { background: #ed984d; }
.darkroom .swatch.hue2 { background: #e8d25b; }
.darkroom .swatch.hue3 { background: #73c37f; }
.darkroom .swatch.hue4 { background: #4ec9c4; }
.darkroom .swatch.hue5 { background: #5f96e6; }
.darkroom .swatch.hue6 { background: #ae81ea; }
.darkroom .swatch.hue7 { background: #e27eb2; }
.darkroom .swatch:hover { box-shadow: 0 0 0 2px rgba(255,255,255,.32); }
.darkroom .swatch:checked { box-shadow: 0 0 0 2px #202326, 0 0 0 4px #fff; }
.darkroom .filmstrip { background: #181a1d; border-top: 1px solid #34393c; padding: 7px 12px; }
.darkroom button.thumb {
  background: #121416; border-radius: 6px; border: 2px solid transparent; padding: 2px;
  box-shadow: none; color: #c4ced4; font-size: 11px;
}
.darkroom button.thumb:hover { border-color: #737d83; }
.darkroom button.thumb:checked, .darkroom button.thumb.selected {
  color: #cdffef; background: #243c36; border-color: #a6eed3; box-shadow: inset 0 0 0 2px #121416;
}
.darkroom .edited { padding: 2px; background: rgba(14,18,22,.94); color: #fff; border: 1px solid rgba(255,255,255,.52); border-radius: 5px; }
.darkroom .welcome { font-size: 20px; font-weight: 600; }
.darkroom separator { background: #4a5157; }
.darkroom .foot button { min-height: 19px; padding: 4px 8px; font-size: 12px; }
.darkroom .foot .frame-tools {
  border: 1px solid rgba(255,255,255,.13); border-top-color: rgba(255,255,255,.22); border-radius: 16px;
  background: linear-gradient(to bottom, rgba(255,255,255,.08), rgba(255,255,255,.03));
}
.darkroom .foot .frame-tools button { padding: 3px 8px; background: transparent; border-color: transparent; box-shadow: none; }
.darkroom .foot .frame-tools button:hover { background: rgba(255,255,255,.1); }
.darkroom .foot .frame-tools button:checked { background: #294c42; color: #b7f9e4; border-color: #528779; }
.darkroom .foot .frame-tools separator { margin: 6px 0; }
.darkroom .foot.narrow { padding-left: 5px; padding-right: 5px; }
.darkroom .foot.narrow button { padding-left: 5px; padding-right: 5px; }
.darkroom .foot.narrow .frame-tools button { padding-left: 5px; padding-right: 5px; }
.darkroom .group.condensed { padding-top: 5px; padding-bottom: 5px; }
.darkroom .group.condensed button.compact { padding: 2px 5px; }
.darkroom .look-tabs button {
  border: none; border-bottom: 2px solid #373c40; border-radius: 0; box-shadow: none;
  padding: 3px 6px 6px; color: #abb5bb; background: transparent;
}
.darkroom .look-tabs button:hover { color: #fff; }
.darkroom .look-tabs button:checked { border-color: #9deccc; color: #b9f8e1; font-weight: 700; }
.darkroom button.look-card {
  border: 2px solid transparent; border-radius: 12px; padding: 3px 3px 4px; font-size: 13px;
  background: linear-gradient(to bottom, #34393e, #2a2f33); box-shadow: inset 0 1px rgba(255,255,255,.07);
}
.darkroom button.look-card:hover { border-color: #66747a; }
.darkroom button.look-card:checked { color: #ccffed; border-color: #a6eed3; background: #24453b; }
.darkroom .look-frame { background: #131619; border-radius: 7px; }
.darkroom .look-check { opacity: 0; margin: 5px; padding: 2px; border-radius: 12px; background: #a6eed3; color: #132922; }
.darkroom .look-card:checked .look-check { opacity: 1; }
)css";
