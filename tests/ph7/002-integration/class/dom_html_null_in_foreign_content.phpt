--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: a NUL in foreign content is U+FFFD, in HTML content dropped, and the null-character tree error is lexbor's
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
set_error_handler(function ($no, $msg) {
    if (str_contains($msg, 'tree error null-character')) {
        echo "  ", preg_replace('/^.*?\): tree error /', '', $msg), "\n";
    }
    return true;
});
$cases = ["<p>\0</p>", "<p>\0", "<p>a\0b", "<div>\0<b>\0</b>", "<svg>\0", "<svg>a\0b", "<svg>\0\0x\0</svg>",
    "<math><mi>x\0y</mi></math>", "<svg><foreignObject>f\0g</foreignObject></svg>", "<svg><desc>\0a</desc></svg>",
    "<math><annotation-xml>\0</annotation-xml></math>", "<table>\0", "<table>\0<tr>", "<p>\0<!--c-->", "\0<p>",
    "<p>a\0b\nc\0d</p>", "<svg>a\nb\0</svg>", "<select>\0<option>\0</select>"];
foreach ($cases as $s) {
    echo json_encode($s), "\n";
    $d = Dom\HTMLDocument::createFromString('<!DOCTYPE html>' . $s);
    echo "  ", bin2hex($d->body->innerHTML), "\n";
    $e = $d->createElementNS('http://www.w3.org/2000/svg', 'svg');
    $d->body->append($e);
    $e->innerHTML = $s;
    echo "  svg context: ", bin2hex($e->innerHTML), "\n";
}
--EXPECT--
"<p>\u0000<\/p>"
  null-character in Entity, line: 1, column: 19
  3c703e3c2f703e
  svg context: 3c703e3c2f703e
"<p>\u0000"
  3c703e3c2f703e
  svg context: 3c703e3c2f703e
"<p>a\u0000b"
  3c703e61623c2f703e
  svg context: 3c703e61623c2f703e
"<div>\u0000<b>\u0000<\/b>"
  null-character in Entity, line: 1, column: 21
  null-character in Entity, line: 1, column: 25
  3c6469763e3c623e3c2f623e3c2f6469763e
  svg context: 3c6469763e3c623e3c2f623e3c2f6469763e
"<svg>\u0000"
  3c7376673eefbfbd3c2f7376673e
  svg context: 3c7376673eefbfbd3c2f7376673e
"<svg>a\u0000b"
  3c7376673e61efbfbd623c2f7376673e
  svg context: 3c7376673e61efbfbd623c2f7376673e
"<svg>\u0000\u0000x\u0000<\/svg>"
  null-character in Entity, line: 1, column: 21-24
  3c7376673eefbfbdefbfbd78efbfbd3c2f7376673e
  svg context: 3c7376673eefbfbdefbfbd78efbfbd3c2f7376673e
"<math><mi>x\u0000y<\/mi><\/math>"
  null-character in Entity, line: 1, column: 26-28
  3c6d6174683e3c6d693e78793c2f6d693e3c2f6d6174683e
  svg context: 3c6d6174683e3c6d693e78efbfbd793c2f6d693e3c2f6d6174683e
"<svg><foreignObject>f\u0000g<\/foreignObject><\/svg>"
  null-character in Entity, line: 1, column: 36-38
  3c7376673e3c666f726569676e4f626a6563743e66673c2f666f726569676e4f626a6563743e3c2f7376673e
  svg context: 3c7376673e3c666f726569676e4f626a6563743e66673c2f666f726569676e4f626a6563743e3c2f7376673e
"<svg><desc>\u0000a<\/desc><\/svg>"
  null-character in Entity, line: 1, column: 27-28
  3c7376673e3c646573633e613c2f646573633e3c2f7376673e
  svg context: 3c7376673e3c646573633e613c2f646573633e3c2f7376673e
"<math><annotation-xml>\u0000<\/annotation-xml><\/math>"
  null-character in Entity, line: 1, column: 38
  3c6d6174683e3c616e6e6f746174696f6e2d786d6c3eefbfbd3c2f616e6e6f746174696f6e2d786d6c3e3c2f6d6174683e
  svg context: 3c6d6174683e3c616e6e6f746174696f6e2d786d6c3eefbfbd3c2f616e6e6f746174696f6e2d786d6c3e3c2f6d6174683e
"<table>\u0000"
  3c7461626c653e3c2f7461626c653e
  svg context: 3c7461626c653e3c2f7461626c653e
"<table>\u0000<tr>"
  null-character in Entity, line: 1, column: 23
  null-character in Entity, line: 1, column: 23
  3c7461626c653e3c74626f64793e3c74723e3c2f74723e3c2f74626f64793e3c2f7461626c653e
  svg context: 3c7461626c653e3c74626f64793e3c74723e3c2f74723e3c2f74626f64793e3c2f7461626c653e
"<p>\u0000<!--c-->"
  null-character in Entity, line: 1, column: 19
  3c703e3c212d2d632d2d3e3c2f703e
  svg context: 3c703e3c212d2d632d2d3e3c2f703e
"\u0000<p>"
  null-character in Entity, line: 1, column: 16
  3c703e3c2f703e
  svg context: efbfbd3c703e3c2f703e
"<p>a\u0000b\nc\u0000d<\/p>"
  null-character in Entity, line: 1, column: 19-25
  3c703e61620a63643c2f703e
  svg context: 3c703e61620a63643c2f703e
"<svg>a\nb\u0000<\/svg>"
  null-character in Entity, line: 1, column: 21-24
  3c7376673e610a62efbfbd3c2f7376673e
  svg context: 3c7376673e610a62efbfbd3c2f7376673e
"<select>\u0000<option>\u0000<\/select>"
  null-character in Entity, line: 1, column: 24
  null-character in Entity, line: 1, column: 33
  3c73656c6563743e3c6f7074696f6e3e3c2f6f7074696f6e3e3c2f73656c6563743e
  svg context: 3c73656c6563743eefbfbd3c6f7074696f6e3eefbfbd3c2f6f7074696f6e3e3c2f73656c6563743e
