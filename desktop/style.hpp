#pragma once

constexpr auto theme = R"css(
window.darkroom { background: #121416; color: #e9edef; font-family: "Noto Sans CJK TC", sans-serif; font-size: 14px; }
.darkroom .bar { background: #202326; border-bottom: 1px solid #303438; padding: 12px 19px; }
.darkroom .brand { font-size: 17px; font-weight: 700; letter-spacing: 1px; }
.darkroom .muted { color: #a4adb5; font-size: 12px; }
.darkroom .file { color: #d4dadd; font-size: 13px; font-weight: 500; }
.darkroom .foot { padding: 7px 16px; background: #1c1f22; border-top: 1px solid #2d3236; }
.darkroom button { color: #e6eaee; background: #30353a; border: 1px solid transparent; border-radius: 7px; padding: 6px 13px; min-height: 22px; min-width: 14px; box-shadow: none; text-shadow: none; font-weight: 500; }
.darkroom button.flat { background: transparent; padding: 5px 9px; }
.darkroom button:hover { background: #3b4247; }
.darkroom button:checked { background: #2a4943; color: #a2f1d9; border-color: #3e7566; }
.darkroom button:disabled { opacity: 0.38; }
.darkroom .export > button { background: #a6eed3; color: #10382e; font-weight: 700; padding: 6px 16px; }
.darkroom .export > button:hover { background: #c4f7e4; }
.darkroom button.primary { background: #a6eed3; color: #10382e; font-weight: 700; padding: 6px 18px; }
.darkroom button.primary:hover { background: #c4f7e4; }
.darkroom .side { background: #202326; border-left: 1px solid #313538; }
.darkroom .heading { font-size: 15px; font-weight: 700; color: #f4f6f7; }
.darkroom .accent { color: #a6eed3; }
.darkroom .smallcaps { font-size: 11px; font-weight: 600; color: #9ba6ae; letter-spacing: 1.3px; }
.darkroom .group { padding: 16px 21px 13px; border-bottom: 1px solid #353a3f; }
.darkroom .number { padding: 1px 5px; min-height: 19px; min-width: 43px; font-size: 12px; font-weight: 500; color: #ccd5dc; background: #2b3035; border-radius: 4px; }
.darkroom .changed { color: #a6eed3; background: #26453f; }
.darkroom .caption { font-size: 13px; color: #d6dce0; }
.darkroom .slider { margin: 1px 0 5px; padding: 5px 6px; }
.darkroom scale trough { min-height: 3px; background: #545c63; border: none; border-radius: 2px; box-shadow: none; }
.darkroom scale.exposure trough, .darkroom scale.contrast trough,
.darkroom scale.highlights trough, .darkroom scale.shadows trough { background: linear-gradient(to right, #394048, #8e979e, #e0e5e7); }
.darkroom scale.temperature trough { background: linear-gradient(to right,#499fe6,#c4d1d4,#ffbe4d); }
.darkroom scale.tint trough { background: linear-gradient(to right,#54ba82,#b0b9bd,#d583c9); }
.darkroom scale.vibrance trough { background: linear-gradient(to right,#797c87,#96ae9d,#71debb); }
.darkroom scale.saturation trough { background: linear-gradient(to right,#81888e,#df8f89,#e3bb63,#5ac88b,#51b1d6,#b182d1); }
.darkroom scale slider { min-width: 12px; min-height: 12px; margin: -6px; background: #f2f5f6; border: 1px solid #1b1e21; border-radius: 50%; box-shadow: 0 1px 3px rgba(0,0,0,.35); }
.darkroom scale slider:hover { background: #abf1d7; }
.darkroom .chart { background: #191c1f; border-radius: 5px; }
.darkroom .notice { background: #2d3939; color: #dcf7ee; padding: 8px 17px; border-radius: 8px; margin: 15px; }
.darkroom .error { background: #643730; color: #fff2ed; }
.darkroom .welcome { font-size: 20px; font-weight: 600; }
.darkroom separator { background: #40474d; }
.darkroom .foot button { min-height: 19px; padding: 4px 9px; font-size: 12px; }
)css";
