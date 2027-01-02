#pragma once

constexpr auto theme = R"css(
window.darkroom { background: #141416; color: #eeeef0; font: 14px "Lato", "Noto Sans CJK TC", sans-serif; }
.darkroom button.tile {border-radius:10px;padding:8px;background:#2a2b2e;}
.darkroom button.tile.selected {border:1px solid #e4e6ea;background:#36393f;}
.darkroom .bar { background: linear-gradient(to bottom, #282c30, #202327); border-bottom: 1px solid #3b3c40; padding: 10px 10px; }
.darkroom .muted { color: #b4b6bc; font-size: 12px; }
.darkroom .file { color: #ededee; font-size: 14px; font-weight: 600; letter-spacing: .25px; }
.darkroom .film-tag { color: #fff3c5; background: rgba(12,14,16,.8); padding: 1px 4px; border-radius: 5px; font-size: 11px; }
.darkroom .foot { padding: 5px 16px; background: #1f2023; border-top: 1px solid #38393d; }
.darkroom button {
  color: #f1f1f2; background: linear-gradient(to bottom, rgba(255,255,255,.115), rgba(255,255,255,.06));
  border: 1px solid rgba(255,255,255,.12); border-top-color: rgba(255,255,255,.23);
  border-radius: 13px; padding: 6px 13px; min-height: 22px; min-width: 14px;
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
  color: #ffffff; background: rgba(180,191,212,.15); border-color: rgba(181,190,210,.42);
  box-shadow: inset 0 1px rgba(255,255,255,.12);
}
.darkroom button:focus-visible, .darkroom scale:focus-visible, .darkroom .color-control:focus-visible {
  outline: 2px solid #c1ccde; outline-offset: 1px;
}
.darkroom button:disabled { opacity: .42; }
.darkroom .export > button, .darkroom button.primary {
  background: linear-gradient(to bottom, #fcfcfc, #d9dbdf); color: #191a1d; font-weight: 600;
  padding: 6px 16px; border-color: #d3d4d7; border-top-color: #ffffff;
  box-shadow: 0 2px 5px rgba(0,0,0,.22), inset 0 -1px rgba(62,64,73,.22);
}
.darkroom .export > button:hover, .darkroom button.primary:hover { background: #ffffff; }
.darkroom .export > button:active, .darkroom button.primary:active { background: #c8cad0; }
.darkroom .side { background: #222326; border-left: 1px solid #36373a; }
.darkroom .heading { font-size: 14px; font-weight: 600; color: #f4f6f7; }
.darkroom .accent { color: #e2e6ef; }
.darkroom .smallcaps { font-size: 11px; font-weight: 600; color: #b6b7bd; letter-spacing: 1.1px; }
.darkroom .group { padding: 12px 15px 10px; border-bottom: 1px solid #393a3e; }
.darkroom button.number {
  padding: 1px 5px; min-height: 19px; min-width: 43px; font-size: 13px;
  font-weight: 500; color: #e4e5e9; background: #323338; border-color: transparent;
  border-radius: 6px; box-shadow: none; font-feature-settings: "tnum";
}
.darkroom button.number.numeric-action { min-width: 32px; min-height: 26px; }
.darkroom.touch-gap button.number.numeric-action { min-height: 40px; }
.darkroom.touch-gap entry.value-entry { min-height: 42px; }
.darkroom.touch-gap scale.slider { padding: 17px 6px; }
.darkroom.touch-gap scale.slider slider { min-height: 16px; min-width: 16px; margin: -8px; }
.darkroom button.number.changed { color: #f6f7fc; background: #414856; }
.darkroom button.number:hover { border-color: #747d8c; }
.darkroom entry.value-entry {
  padding: 0 4px; min-height: 28px; min-width: 44px; font-size: 13px;
  color: #ededee; background: #323338; border: 1px solid transparent;
  border-radius: 6px; box-shadow: none; font-feature-settings: "tnum";
}
.darkroom entry.value-entry.changed { color: #f6f7fc; background: #414856; }
.darkroom entry.value-entry:hover { border-color: #747d8c; }
.darkroom entry.value-entry:focus-within { border-color: #e2e6ef; background: #16191c; }
.darkroom entry.value-entry.invalid { border-color: #ff897c; background: #472525; }
.darkroom button.compact { font-size: 13px; padding: 3px 8px; min-height: 20px; }
.darkroom .color-actions button.compact { min-height: 26px; border-radius: 11px; }
.darkroom.touch-gap .color-actions button.compact { min-height: 36px; }
.darkroom.touch-gap .segments button { min-height: 34px; }
.darkroom .caption { font-size: 13px; color: #e0e1e4; }
.darkroom .slider { margin: 0; padding: 7px 6px; }
.darkroom scale.slider:focus-visible { outline-offset: -1px; border-radius: 5px; }
.darkroom scale.fine-tune slider { background: #e2e6ef; box-shadow: 0 0 0 4px rgba(184,196,217,.24); }
.darkroom scale trough { min-height: 3px; background: #616970; border: none; border-radius: 2px; box-shadow: none; }
.darkroom scale highlight { margin: 0; min-height: 3px; background: transparent; border: none; box-shadow: none; }
.darkroom scale.exposure trough, .darkroom scale.contrast trough,
.darkroom scale.highlights trough, .darkroom scale.shadows trough,
.darkroom scale.whites trough, .darkroom scale.blacks trough { background: linear-gradient(to right, #454c54, #929aa0, #e0e5e7); }
.darkroom scale.temperature trough { background: linear-gradient(to right,#499fe6,#c4d1d4,#ffbe4d); }
.darkroom scale.tint trough { background: linear-gradient(to right,#54ba82,#b0b9bd,#d583c9); }
.darkroom scale.vibrance trough { background: linear-gradient(to right,#878993,#a499bf,#a685ed); }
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
  min-width: 12px; min-height: 12px; margin: -6px; background: #eef2f4; border: 1px solid #1f2023;
  border-radius: 50%; box-shadow: 0 1px 3px rgba(0,0,0,.4); transition: box-shadow 110ms;
}
.darkroom scale slider:hover, .darkroom scale slider:active { background: #ffffff; box-shadow: 0 0 0 4px rgba(184,196,217,.18); }
.darkroom .chart { background: #191a1c; border-radius: 6px; }
.darkroom .notice, .darkroom .glass-tools {
  background: linear-gradient(165deg, rgba(62,70,76,.87), rgba(25,30,35,.78) 55%, rgba(44,52,57,.82));
  border: 1px solid rgba(255,255,255,.24); border-top-color: rgba(255,255,255,.48);
  border-bottom-color: rgba(255,255,255,.32); border-radius: 22px;
  box-shadow: inset 0 1px 2px rgba(255,255,255,.12), inset 0 -1px 2px rgba(255,255,255,.075),
              0 3px 9px rgba(0,0,0,.27);
}
.darkroom .notice { color: #f7f7f8; padding: 8px 17px; margin: 12px; border-radius: 16px; }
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
  font-weight: 600; color: white; border-color: rgba(255,255,255,.17); border-top-color: rgba(255,255,255,.33);
  background: linear-gradient(to bottom, rgba(255,255,255,.2), rgba(255,255,255,.11));
  box-shadow: 0 1px 4px rgba(0,0,0,.18), inset 0 -1px rgba(255,255,255,.08);
}
.darkroom .glass-tools button:active, .darkroom .segments button:active { background: rgba(255,255,255,.25); }
.darkroom .glass-tools button.primary { color: #18191b; background: #e2e6ef; }
.darkroom .glass-tools button.primary:hover { background: #ffffff; }
.darkroom .segments {
  background: #191a1c; border: 1px solid rgba(255,255,255,.075); border-radius: 20px;
  padding: 3px; box-shadow: inset 0 1px 3px rgba(0,0,0,.25);
}
.darkroom .segments button { min-height: 19px; padding: 4px 5px; font-size: 13px; }
.darkroom .segments.channels button { padding: 3px 2px; border-width: 2px; }
.darkroom .segments.channels button:checked { background: #34393e; }
.darkroom .segments button.adjusted { box-shadow: inset 0 -2px #a7b5cb; }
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
.darkroom .swatch:checked { box-shadow: 0 0 0 2px #222326, 0 0 0 4px #fff; }
.darkroom .filmstrip { background: #1a1b1d; border-top: 1px solid #36373a; padding: 7px 12px; }
.darkroom button.thumb {
  background: #141416; border-radius: 6px; border: 2px solid transparent; padding: 2px;
  box-shadow: none; color: #c4ced4; font-size: 11px;
}
.darkroom button.thumb:hover { border-color: #737d83; }
.darkroom button.thumb:checked, .darkroom button.thumb.selected {
  color: #f5f5f6; background: #36393f; border-color: #e2e6ef; box-shadow: inset 0 0 0 2px #141416;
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
.darkroom .foot .frame-tools button:checked { background: #434954; color: #ffffff; border-color: #828c9e; }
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
.darkroom .look-tabs button:checked { border-color: #d3d6de; color: #ffffff; font-weight: 600; }
.darkroom button.look-card {
  border: 2px solid transparent; border-radius: 12px; padding: 3px 3px 4px; font-size: 13px;
  background: linear-gradient(to bottom, #34393e, #2a2f33); box-shadow: inset 0 1px rgba(255,255,255,.07);
}
.darkroom button.look-card:hover { border-color: #66747a; }
.darkroom button.look-card:checked { color: #ffffff; border-color: #e2e6ef; background: #36393f; }
.darkroom .look-frame { background: #131619; border-radius: 7px; }
.darkroom .look-check { opacity: 0; margin: 5px; padding: 2px; border-radius: 12px; background: #e2e6ef; color: #171718; }
.darkroom .look-card:checked .look-check { opacity: 1; }
)css";
