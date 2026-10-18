--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A running error handler that calls restore_error_handler() is put back under the level the restore popped
--FILE--
<?php
// php hides a running error handler and puts it back when it returns, unless the
// handler installed another one. The LEVEL travels apart from the handler and starts
// at 0, so a handler that restores while it runs is put back under the level the
// restore popped: still installed, called for nothing.
ini_set('display_errors', '0');
ini_set('log_errors', '0');
function raise(string $what): void {
    error_clear_last();
    trigger_error($what, E_USER_NOTICE);
    $e = error_get_last();
    if (($e['message'] ?? null) === $what) { echo "  $what: the engine reported it\n"; }
}
function show(string $label, callable $setup): void {
    echo "== $label\n";
    $setup();
    raise('1'); raise('2'); raise('3');
    echo "  installed: ", get_error_handler() === null ? 'none' : 'yes', "\n";
    while (set_error_handler(null) !== null || get_error_handler() !== null) {}
    for ($i = 0; $i < 10; $i++) { restore_error_handler(); }
}
function g($no, $s) { echo "  $s: g\n"; return true; }
function k($no, $s) { echo "  $s: k\n"; return true; }
show('removes itself', function () {
    set_error_handler(function ($no, $s) { echo "  $s: h\n"; restore_error_handler(); return true; });
});
show('removes itself, back to g', function () {
    set_error_handler('g');
    set_error_handler(function ($no, $s) { echo "  $s: h\n"; restore_error_handler(); return true; });
});
show('removes itself over a null entry', function () {
    set_error_handler(null);
    set_error_handler(function ($no, $s) { echo "  $s: h\n"; restore_error_handler(); return true; });
});
show('restores twice', function () {
    set_error_handler(function ($no, $s) { echo "  $s: h\n"; restore_error_handler(); restore_error_handler(); return true; });
});
show('restores, then sets null', function () {
    set_error_handler(function ($no, $s) { echo "  $s: h\n"; restore_error_handler(); set_error_handler(null); return true; });
});
show('sets null only', function () {
    set_error_handler(function ($no, $s) { echo "  $s: h\n"; set_error_handler(null); return true; });
});
show('installs k', function () {
    set_error_handler(function ($no, $s) { echo "  $s: h\n"; set_error_handler('k'); return true; });
});
// the probe libraries make for the current handler: set one, restore it at once
show('probes the current handler', function () {
    set_error_handler(function ($no, $s) { echo "  $s: h\n"; $prev = set_error_handler('var_dump'); restore_error_handler(); return true; });
});
show('raises inside', function () {
    set_error_handler(function ($no, $s) { echo "  $s: h\n"; if ($s !== 'inner') { trigger_error('inner', E_USER_NOTICE); } return true; });
});
--EXPECT--
== removes itself
  1: h
  2: the engine reported it
  3: the engine reported it
  installed: yes
== removes itself, back to g
  1: h
  2: g
  3: g
  installed: yes
== removes itself over a null entry
  1: h
  2: the engine reported it
  3: the engine reported it
  installed: yes
== restores twice
  1: h
  2: the engine reported it
  3: the engine reported it
  installed: yes
== restores, then sets null
  1: h
  2: the engine reported it
  3: the engine reported it
  installed: yes
== sets null only
  1: h
  2: h
  3: h
  installed: yes
== installs k
  1: h
  2: k
  3: k
  installed: yes
== probes the current handler
  1: h
  2: h
  3: h
  installed: yes
== raises inside
  1: h
  2: h
  3: h
  installed: yes
