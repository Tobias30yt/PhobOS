# PhobOS browser foundation

The native Browser app uses [Lexbor 3.0.0](https://github.com/lexbor/lexbor/releases/tag/v3.0.0)
for HTML, DOM, URL and CSS parsing, plus selector matching.
[QuickJS 2026-06-04](https://bellard.org/quickjs/) executes JavaScript natively.
QuickJS uses the MIT license; its source and license are vendored and its
provenance is recorded in `port/quickjs/upstream.json`. Lexbor is Apache-2.0
licensed; its original `LICENSE` and `NOTICE` are included under
`vendor/lexbor-3.0.0`. Version and archive provenance are recorded in
`port/lexbor/upstream.json`. The text layout and desktop integration are PhobOS
code. This supports a bounded subset of browser layout and DOM APIs, not a complete web platform.

## Build and open

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/build.ps1 -CompileOnly
```

Use the normal PhobOS launcher, then enter either shell command:

```text
browser
browser http://example.com/
```

The desktop Browser launcher and Win+B also open the app. Startup displays
`about:home` without a network request; its styled counter button demonstrates
CSS and JavaScript. `about:blank` opens an empty page.

| Control | Action |
| --- | --- |
| Ctrl+L, type an address or search, Enter | Open the URL or search Google |
| Tab | Toggle address editing |
| Toolbar arrows / R | Back, forward, reload |
| Left / Right / R outside address editing | Back, forward, reload |
| Page Up / Page Down | Scroll |
| Click a link | Navigate to that link |

Recognized hostnames without a scheme default to HTTP; a plain word opens Google
Search over HTTPS. Explicit `https://` uses the existing
system TLS service, including certificate and hostname verification. See
[NETWORK.md](NETWORK.md) for network configuration and TLS details.

## Implemented behavior

- HTML document parsing with entities and malformed-markup recovery through
  Lexbor; plain-text responses preserve line breaks.
- Headings, paragraphs, bold text, lists, preformatted text, decoded same-origin
  PNG images, image alternative text and clickable links. Layout reflows with
  window width.
- Relative links and redirects, a document's base URL, and same-document ID
  anchor navigation. Reload refetches even when the address has a fragment.
- A 16-entry back/forward history. Failed requests retain the previous document
  and history, with the error shown in the status area.
- Up to five redirects, with a shared 10-second network deadline. An HTTPS
  redirect to HTTP is rejected.
- HTML and text MIME types; unsupported response types are reported instead of
  being treated as markup. Script, style, template and hidden content are omitted.
- UTF-8 decoding with replacement for malformed input. The system TrueType
  renderer supports composite glyphs used by accented Latin characters; other
  character encodings are not converted. Glyph coverage depends on the active
  system font.

Each response is limited to 128 KiB. Lexbor allocations share a 12 MiB payload
budget. Layout is bounded to 32,768 glyphs, 128 links, 128 anchors, a 128-frame
traversal stack and 65,536 node visits. The status area reports truncated layout.
These are prototype resource limits, not process isolation: the parser and app
currently run inside the kernel.

Full Flexbox/Grid compatibility, positioning, animations, interactive forms, cookies, downloads,
tabs and multimedia are not implemented. Loading repaints the status
before fetching, but the fetch is synchronous and temporarily blocks GUI input;
there is no cancellation or background loading yet. Initial cross-document
fragment scrolling and complete browser navigation semantics are also pending.
The transport currently uses the system HTTP/1.1 client, not HTTP/2 or HTTP/3.

## CSS and JavaScript

CSS supports `<style>`, style attributes and same-origin linked stylesheets.
Lexbor parses declarations and selectors; the PhobOS cascade considers source
order, selector specificity, inline styles and `!important`. The renderer handles
color, background-color, font-size, font-weight, display (none/inline/block/flex/grid),
white-space, margin/padding, width/height, line-height, text alignment,
underlining and italic/oblique font styling. Text color and font properties
inherit. Solid borders support the `border` shorthand, width, color and
`border-radius`. Block boxes support `box-sizing:content-box/border-box`,
`min-width`, `max-width`, `min-height` and horizontal auto margins. `max-height`
currently constrains image sizing only. Font sizes are clamped to 8-72px and
raster glyphs are scaled from the system font. Length support covers px,
percentages, em, rem and pt; unsupported values are ignored. The current rem
reference is fixed at 20px, and fractional pixel lengths are rounded down. Same-origin
`image/png` `<img>` resources are decoded and scaled; GIF, JPEG, WebP, SVG, CSS
background images and cross-origin images are not implemented. Fetched
subresources are bounded to 256 KiB and decoded images to two million pixels per
page.

Flexbox supports element children with:

- Row and row-reverse directions, `flex-grow`, `flex-shrink`, `flex-basis` and the
  `flex` shorthand, including min/max constraints and fractional flex factors.
- `flex-wrap:wrap`, independent row/column gaps and `justify-content`.
- Stable `order`, `align-items`/`align-self` start, center, end and stretch, plus
  nested containers. Glyphs, boxes, images and anchor targets move together.
- Column and column-reverse flow, gaps, cross-axis alignment and main-axis
  justification for fixed-height containers. Column grow/shrink and wrapping
  are still pending.

Grid now supports a bounded subset of [CSS Grid Layout](https://www.w3.org/TR/css-grid-1/):

- `grid-template-columns` and `grid-template-rows` with fixed lengths,
  percentages, `fr`, `auto`, text-based `min-content`/`max-content`, `minmax()`
  and integer `repeat()`; fractional rows use a definite container height when
  available. Empty grids retain their explicit rows.
- `grid-auto-columns` / `grid-auto-rows`, row-major automatic placement and
  `grid-auto-flow:row dense`. Explicitly positioned items reserve their cells
  before automatic items are placed.
- `grid-column` / `grid-row` and their start/end longhands, numeric lines,
  negative explicit-grid line numbers and `span`. Items can span several rows
  and columns. Stable `order` is shared with Flexbox.
- `repeat(auto-fit,minmax(100px,1fr))` and `auto-fill` for responsive columns.
  This currently supports one repeated track with a positive fixed minimum,
  as the entire column template. Auto-fit collapses unused columns and gutters.
- Row/column gaps (including the legacy grid-gap aliases), justify/align-items,
  justify/align-self, place-items/place-self and container content alignment.
  Start alignment preserves intrinsic auto widths; normal alignment stretches
  auto tracks. Grid and Flexbox can be nested within each other.
- CSS variables, media queries and JavaScript changes to track definitions
  trigger reflow. Glyphs, boxes, images, anchors and mouse targets follow the
  resulting grid placement.

Grid is limited to 16 columns, 16 explicit rows, 64 total rows and 64 element
children per container. Extra expansion from fractional rows with an indefinite
container height is capped at 65,536px per track to keep extreme ratios bounded.
Named lines/areas, subgrid, grid/grid-template/grid-area
shorthands, column-major auto-placement, automatic repetition in rows,
anonymous text items and implicit tracks before the explicit grid remain
unsupported. Intrinsic sizing is based on the bounded text renderer rather
than the complete multi-pass Grid sizing algorithm; complex spanning content,
replaced elements, percentage heights, baseline alignment and auto margins
still need work. Inline-grid currently occupies a block box.

Custom properties (`--name`) participate in the cascade and inherit. `var()`
supports nested fallbacks, references declared after use, cycle rejection and
`initial`/`inherit`/`unset` on custom properties. JavaScript style changes trigger
resolution and repaint. Invalid computed values do not restore an earlier
winning declaration. Resolution is bounded to 512 custom-property entries and
512 declarations using variables, 255-byte values and 16 dependency levels;
escaped custom-property identifiers and the full CSS token-substitution rules
are not implemented.

Width media queries support `screen`, `all`, `print`, `only`, `not`, `and`, comma
alternatives and nested `@media`, with `width`, `min-width` and `max-width` in
absolute lengths (including rem). Queries are reevaluated when viewport width
changes. Height, orientation, range syntax, preference features, container
queries, imports and other at-rules are not implemented.

This remains a CSS subset. Flex containers are limited to 64 element children;
anonymous text flex items fall back to block flow. Intrinsic sizing uses bounded
text measurement; replaced elements, complex descendant formatting and full
whitespace semantics need more work. Flex auto margins, baseline alignment,
`align-content`, wrap-reverse and writing modes are pending. Inline-block and
inline-flex currently use block boxes; margins do not collapse.
Positioning, inline backgrounds, `calc()`, full sizing/overflow semantics,
transforms, animations, advanced color spaces and full browser defaults remain
unimplemented. Supported colors include hex, a basic set of named colors and
opaque rgb()/rgba().

QuickJS provides modern JavaScript language features. The DOM facade exposes:

- `document.getElementById`, `querySelector`, `querySelectorAll`, `body`, `head`,
  `documentElement`, `title`, `URL` and `readyState`.
- `textContent`, `innerText`, `innerHTML`, attributes, `id`, `className`,
  `classList`, `style`, `createElement`, `createTextNode`, `appendChild`, `append`,
  `remove`, parent/children access.
- Click handlers via `onclick` or `addEventListener`, bubbling,
  `preventDefault`, `stopPropagation`, and `DOMContentLoaded`/`load` events.
- `console.log/warn/error` to the serial log, `setTimeout`/`setInterval`, clear
  functions, `performance.now`, and bounded Promise job processing.

Classic inline and same-origin external scripts run in document order **after**
HTML parsing. Module loading, async/defer scheduling, fetch/XMLHttpRequest,
WebSockets, workers, storage and the wider browser API surface are absent.
QuickJS's OS/file/process bindings are never installed. This does not make the
kernel parser or interpreter a process sandbox.

Subresource loading allows up to 24 CSS/script files, 64 KiB each and 256 KiB
combined, with a shared 8-second deadline. Cross-origin URLs and redirects are
blocked for subresources. Each page has an 8 MiB JS heap limit and a 48 KiB JS
stack budget. Evaluation is interrupted after 150 guest milliseconds or 2,000
interpreter interrupt checks; a timed-out page's scripting is disabled until
navigation/reload. Timers are capped at 32, DOM handles/styles at 2,048, CSS rules
at 256, and JS-created text/attribute data at 512 KiB cumulatively per page.
CSS, script and runtime errors appear in the footer; the document remains visible.
The DOM facade is deliberately limited and does not provide complete standards
compatibility (for example, replaced descendant handles become invalid).

## Code structure

- `apps/browser/document.c`: DOM ownership, URL resolution, bounded text layout
  and links. Its measurement callback keeps it independent of the framebuffer.
- `apps/browser/style.c` and `style_values.inc`: CSS cascade, property values,
  custom-property resolution and width media queries.
- `apps/browser/flex.c`: flex sizing and the shared child-layout/placement helpers.
- `apps/browser/grid.c` and `style_grid.inc`: track grammar, Grid placement,
  bounded track sizing and item alignment.
- `apps/browser/grid_selftest.c`: track, span, auto-placement, responsive and
  intrinsic-sizing regression tests.
- `apps/browser/css_selftest.c`: geometry, cascade and responsive regression tests.
- `apps/browser/script.c` and `bootstrap.js`: QuickJS lifecycle and DOM/event bindings.
- `apps/browser/resources.c`: bounded same-origin CSS/script fetching.
- `apps/browser/view.c`: themed rendering, clipping and link hit testing.
- `kernel/browser/browser.c`: navigation, HTTP metadata, redirects and history.
- `graphics/window/manager.c`: address bar, toolbar and window input.
- `kernel/network/http.c`: backward-compatible `ph_net_http_get_ex`, exposing
  response Content-Type and Location alongside the existing HTTP API.
- `port/lexbor/memory.c`: kernel allocator adapter and allocation budget.
- `tools/build_lexbor.py`: cached freestanding library build; upstream source
  files remain unchanged.

## Verification

After building, run:

```powershell
py tools/test_browser.py
py tools/test_browser.py --model-only
py tools/test_network.py
```

The browser test boots the actual EFI image in headless QEMU. Guest tests cover
URL normalization, entities, UTF-8 decoding, hidden content, links, wrapping,
deep nesting, layout limits and repeated DOM destruction with allocator checks.
Local HTTP fixtures cover navigation, redirects, plain text, fragment reload,
malformed responses and failed-navigation preservation. GUI checks exercise the
address bar, scrolling, back/forward/reload and an actual mouse click on a link. CSS/JS tests check cascade precedence,
backgrounds and widths, dynamic text/classes, node creation, stale-handle
rejection, Promise callbacks, exception recovery, loop interruption and complete
heap cleanup. A second GUI fixture loads external CSS/JS, runs a timer and
updates a styled counter through a real mouse click. CSS compatibility tests
check proportional growth/shrinkage, simultaneous min/max constraints, fractional
factors, wrapping, nested flex, order/reverse directions, alignment, box sizing,
percentage sizing, variable inheritance/fallback/cycles and viewport changes.
A flex GUI fixture checks pixel dimensions and order, clicks the positioned
button and verifies a JavaScript custom-property change in the framebuffer.
Grid tests cover fractional/fixed/intrinsic tracks, repeat/minmax, auto-fit/fill,
sparse/dense placement, line numbers and spans, gaps, alignment, empty grids,
nested layouts, anchor positions and repeated responsive reflow with allocator
checks. The Grid GUI fixture measures rendered cells, clicks a button spanning
two rows and checks a JavaScript track-width change in the framebuffer.
Screenshots, serial output and an EFI hash are saved under `build/browser-test`.
The persistent storage image is opened with `snapshot=on`. `--model-only`
runs the guest parser/layout/JS checks without HTTP or GUI fixtures, saving its
own report under `build/browser-model-test`. Each automated wait has an
independent timeout, so slow earlier phases do not exhaust later GUI waits.

`browsertest` runs parser/layout checks directly in the PhobOS shell;
`browsertest http://10.0.2.2:PORT` additionally expects the HTTP fixtures supplied
by the host test script. Successful runs print `BROWSER_ALL_PASS`.
