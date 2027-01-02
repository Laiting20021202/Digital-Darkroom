#pragma once
inline constexpr auto film_style=R"css(
.darkroom .film-head { padding-bottom: 7px; border-bottom: 1px solid rgba(155,159,167,.28); }
.darkroom .film-head .film-title { font-size: 17px; font-weight: 600; }
.darkroom .film-head .film-subtitle { font-size: 15px; font-weight: 600; }
.darkroom .film-head button:not(.number), .darkroom button.film-entry,
.darkroom .film-collection > button {
  min-height: 26px; padding: 4px 11px; border: 1px solid rgba(180,184,191,.18);
  border-radius: 12px; color: #ecedef; background: #303236; box-shadow: none;
  text-shadow: none; -gtk-icon-shadow: none;
}
.darkroom .film-head button:not(.number):hover, .darkroom button.film-entry:hover,
.darkroom .film-collection > button:hover { background: #3b3e43; }
.darkroom .film-head button.primary, .darkroom .film-head button.primary:hover {
  color: #18191b; background: #f1f1f2; border-color: transparent;
}
.darkroom .film-head button:checked:not(.primary) { border-color:#c7cbd2; color:#fff; }
.darkroom button.film-entry .accent { color: #c1c9d4; }
.darkroom .film-collection .film-series {
  color: #c6c8cc; font-weight: 500; font-size: 13px; margin: 6px 0 2px;
}
.darkroom .film-series separator { background: rgba(162,166,174,.24); min-height: 1px; }
.darkroom .film-collection button.film-tile {
  border-radius: 13px; border: 1px solid transparent; padding: 8px 1px 7px;
  color: #ecedef; background: #292b2e; font-size: 14px; font-weight: 400;
  box-shadow: none; text-shadow: none;
}
.darkroom .film-collection button.film-tile:hover { border-color: #777d85; }
.darkroom .film-collection button.film-tile:checked { border-color: #eeeff1; }
.darkroom .film-check { opacity: 0; margin: 5px 0 0 12px; -gtk-icon-shadow: none; }
.darkroom .film-tile:checked .film-check { opacity: 1; }
.darkroom .film-collection button:focus-visible { outline-color: #aebed1; outline-offset: -3px; }
.darkroom .film-collection button.film-star {
  min-width: 42px; min-height: 42px; padding: 0; color: #a1a6ad;
  background: transparent; border: 1px solid transparent; box-shadow: none; -gtk-icon-shadow: none;
}
.darkroom .film-collection button.film-star:checked,
.darkroom .film-collection button.film-star:hover { color: #f6f6f7; }
.darkroom.light .film-head button:not(.number), .darkroom.light button.film-entry,
.darkroom.light .film-collection > button {
  color: #212226; background: #fafafa; border-color: rgba(44,46,52,.14); box-shadow: none;
}
.darkroom.light .film-head button:not(.number):hover, .darkroom.light button.film-entry:hover,
.darkroom.light .film-collection > button:hover { background: #efeff1; }
.darkroom.light .film-head button:checked:not(.primary) { color: #161719; border-color:#5f6268; }
.darkroom.light .film-head button.primary, .darkroom.light .film-head button.primary:hover {
  background: #202124; color: #fff; border-color: transparent;
}
.darkroom.light button.film-entry .accent { color: #485565; }
.darkroom.light .film-collection .film-series { color: #54575d; }
.darkroom.light .film-collection button:focus-visible { outline-color: #54687f; }
.darkroom.light .film-collection button.film-tile { background: #fcfcfc; color: #222327; }
.darkroom.light .film-collection button.film-tile:hover { border-color: #9ba0a8; }
.darkroom.light .film-collection button.film-tile:checked { border-color: #242529; }
.darkroom.light .film-collection button.film-star { color: #727781; background: transparent; }
.darkroom.light .film-collection button.film-star:checked,
.darkroom.light .film-collection button.film-star:hover { color: #18191c; }
)css";
