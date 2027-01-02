#pragma once
inline constexpr auto film_style=R"css(
.darkroom .film-head { border-bottom: 1px solid rgba(168,184,190,.2); }
.darkroom .film-head button:not(.number), .darkroom button.film-entry { min-height: 29px; padding: 5px 10px; }
.darkroom .film-head .value-entry { min-height: 21px; }
.darkroom .film-collection .film-series { color: #c7d1d6; font-weight: 600; font-size: 13px; margin: 10px 0 3px; }
.darkroom button.film-tile {
  border-radius: 14px; border: 2px solid transparent; padding: 6px 1px 7px; color: #edf1f4;
  background: linear-gradient(to bottom, #282c30, #202326); box-shadow: none; font-size: 13px;
}
.darkroom button.film-tile:hover { border-color: #58646b; }
.darkroom button.film-tile:checked { border-color: #a2efd5; color: #c2fae8; background: #253d38; }
.darkroom .film-check { opacity: 0; color: #122b24; background: #a2efd5; border-radius: 16px; padding: 3px; margin: 7px; }
.darkroom .film-tile:checked .film-check { opacity: 1; }
.darkroom button.film-star {
  min-width: 38px; min-height: 38px; padding: 2px; font-size: 20px; color: #aeb8be;
  background: transparent; border-color: transparent; box-shadow: none;
}
.darkroom button.film-star:checked { color: #ffd477; }
.darkroom button.film-star:hover { color: #fff0c2; }
.darkroom.light .film-head button:not(.primary), .darkroom.light button.film-entry,
.darkroom.light .film-collection button:not(.film-tile):not(.film-star) {
  color: #223a33; background: #f8fbfa; border-color: #ccd8d3;
}
.darkroom.light .film-head button:checked { color: #18563e; background: #d6f4e6; }
.darkroom.light .film-head button.primary { color: #123f2e; background: #9ce5c9; }
.darkroom.light .film-head .heading, .darkroom.light .film-head .caption,
.darkroom.light .film-collection checkbutton, .darkroom.light button.film-entry .accent { color: #26423b; }
.darkroom.light .film-collection .film-series, .darkroom.light .film-collection .muted { color: #46534e; }
.darkroom.light button.film-tile { background: linear-gradient(to bottom, #f8faf9, #e8eeec); color: #24332f; }
.darkroom.light button.film-tile:hover { border-color: #a1b5ae; }
.darkroom.light button.film-tile:checked { background: #d8f3e8; color: #124d39; border-color: #24765c; }
.darkroom.light button.film-star { color: #5c6864; background: transparent; }
.darkroom.light button.film-star:checked { color: #a26800; }
)css";
