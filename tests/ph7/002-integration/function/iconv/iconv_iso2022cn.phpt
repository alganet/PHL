--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: iconv's ISO-2022-CN is glibc's converter, byte for byte
--SKIPIF--
<?php
// The rows are glibc's own tables and grammar, which PHL reproduces on every
// platform; a php over another iconv (libiconv on macOS and Windows) answers
// its library's, so only the oracle is skipped there.
if (function_exists('zend_version') && (!defined('ICONV_IMPL') || ICONV_IMPL !== 'glibc')) {
    echo 'skip the oracle iconv is not glibc';
}
?>
--FILE--
<?php
/* glibc's ISO-2022-CN: GB 2312 or CNS 11643 plane 1 behind SO, whichever was
 * designated last (GB 2312 with none -- and a designation inside SO changes
 * nothing until the next SO), plane 2 behind `ESC N`. Its writer tries the SO
 * set in use first, then plane 2, then the other; it writes escapes only when
 * the set changes, so a second plane-2 character goes out bare; a newline
 * drops its designations, and the end of the text writes SI while anything is
 * in force. Its rows end at 0x77 (GB 2312) and 0x7D (plane 1). */
$msg = '';
set_error_handler(function ($no, $str) use (&$msg) { $msg = $str; return true; });
$r = function ($x) use (&$msg) { $m = $msg; $msg = ''; return ($x === false ? 'false' : bin2hex($x)) . ($m !== '' ? " [$m]" : ''); };
foreach (['ISO-2022-CN', 'ISO2022CN', 'CSISO2022CN'] as $cs) echo $cs, ": ", $r(iconv($cs, 'UTF-8', "\x1b\$)A\x0eVP\x0f")), "\n";
foreach (["\x0eVP\x0f", "\x1bN!!", "\x1b\$)A\x0eVP\x1b\$)G!+\x0f", "\x1b\$)G\x0e!+\x0f\n\x0e!+\x0f", "\x1b\$)X", "\x1b\$)", "\x1b\$)A\x0e~", "\x1b\$)A\x0eV", "\x1b\$)A\x0e~~A", "\x1b\$*H\x1bN\x7f!Z", "\x80A"] as $s) {
    echo bin2hex($s), ": ", $r(iconv('ISO-2022-CN', 'UTF-8', $s)), " | ", $r(iconv('ISO-2022-CN', 'UTF-8//IGNORE', $s)), " | len ", $r(iconv_strlen($s, 'ISO-2022-CN')), "\n";
}
foreach (["中文", "中\n文", "A中B", "中BB", "\u{4e42}", "\u{4e42}\u{9f98}", "中\u{4e42}\u{4e42}乾", "\u{fe30}中", "中\u{fe30}", "A\u{4e42}中", "\u{2460}\u{1F600}"] as $u) {
    echo bin2hex($u), ": ", $r(iconv('UTF-8', 'ISO-2022-CN', $u)), " | ", $r(iconv('UTF-8', 'ISO-2022-CN//IGNORE', $u)), " | ", $r(iconv('UTF-8', 'ISO-2022-CN//TRANSLIT', $u)), "\n";
}
echo $r(iconv('UTF-8', 'ISO-2022-CN//TRANSLIT', "\u{3300}")), " ", $r(iconv_substr("\x1b\$)A\x0eVPNDAB\x0f", 1, 2, 'ISO-2022-CN')), "\n";
foreach (["坤éé坤\n坤éé坤\n", "A中A中"] as $v) echo str_replace("\r\n", "|", $r(iconv_mime_encode('S', $v, ['input-charset' => 'UTF-8', 'output-charset' => 'ISO-2022-CN', 'scheme' => 'Q', 'line-length' => 30]))), "\n";
$o = ''; foreach (["\x1b\$)A\x0e", "\x1b\$)G\x0e", "\x1b\$*H\x1bN"] as $p) for ($l = 0x20; $l <= 0x80; $l++) for ($c = 0x20; $c <= 0x80; $c++) { $s = $p . chr($l) . chr($c); $o .= $r(iconv('ISO-2022-CN', 'UTF-8', $s)) . $r(iconv('ISO-2022-CN', 'UTF-8//IGNORE', $s . 'Z')) . ','; } echo "cells: ", md5($o), "\n";
--EXPECT--
ISO-2022-CN: e4b8ad
ISO2022CN: e4b8ad
CSISO2022CN: e4b8ad
0e56500f: e4b8ad | e4b8ad | len 31
1b4e2121: e4b982 | e4b982 | len 31
1b2429410e56501b242947212b0f: e4b8adefbd9e | e4b8adefbd9e | len 32
1b2429470e212b0f0a0e212b0f: efb8b00aefb8b0 | efb8b00aefb8b0 | len 33
1b242958: 1b242958 | 1b242958 | len 34
1b2429: false [iconv(): Detected an incomplete multibyte character in input string] | false [iconv(): Detected an incomplete multibyte character in input string] | len false [iconv_strlen(): Detected an incomplete multibyte character in input string]
1b2429410e7e: false [iconv(): Detected an illegal character in input string] |  | len false [iconv_strlen(): Detected an illegal character in input string]
1b2429410e56: false [iconv(): Detected an incomplete multibyte character in input string] | false [iconv(): Detected an incomplete multibyte character in input string] | len false [iconv_strlen(): Detected an incomplete multibyte character in input string]
1b2429410e7e7e41: false [iconv(): Detected an illegal character in input string] | false [iconv(): Detected an incomplete multibyte character in input string] | len false [iconv_strlen(): Detected an illegal character in input string]
1b242a481b4e7f215a: false [iconv(): Detected an illegal character in input string] | 215a | len false [iconv_strlen(): Detected an illegal character in input string]
8041: false [iconv(): Detected an illegal character in input string] | 41 | len false [iconv_strlen(): Detected an illegal character in input string]
e4b8ade69687: 1b2429410e56504e440f | 1b2429410e56504e440f | 1b2429410e56504e440f
e4b8ad0ae69687: 1b2429410e56500f0a1b2429410e4e440f | 1b2429410e56500f0a1b2429410e4e440f | 1b2429410e56500f0a1b2429410e4e440f
41e4b8ad42: 411b2429410e56500f420f | 411b2429410e56500f420f | 411b2429410e56500f420f
e4b8ad4242: 1b2429410e56500f42420f | 1b2429410e56500f42420f | 1b2429410e56500f42420f
e4b982: 1b242a481b4e21210f | 1b242a481b4e21210f | 1b242a481b4e21210f
e4b982e9be98: 1b242a481b4e212172440f | 1b242a481b4e212172440f | 1b242a481b4e212172440f
e4b8ade4b982e4b982e4b9be: 1b2429410e56501b242a481b4e21212121472c0f | 1b2429410e56501b242a481b4e21212121472c0f | 1b2429410e56501b242a481b4e21212121472c0f
efb8b0e4b8ad: 1b2429470e212b44630f | 1b2429470e212b44630f | 1b2429470e212b44630f
e4b8adefb8b0: 1b2429410e56501b242947212b0f | 1b2429410e56501b242947212b0f | 1b2429410e56501b242947212b0f
41e4b982e4b8ad: 411b242a481b4e21211b24294156500f | 411b242a481b4e21211b24294156500f | 411b242a481b4e21211b24294156500f
e291a0f09f9880: false [iconv(): Detected an illegal character in input string] | 1b2429410e22590f | 1b2429410e22590f3a2d440f
0f3f0f 1b2429410e4e4441420f
533a203d3f49534f2d323032322d434e3f513f4024282628263d30463f3d0d0a203d3f49534f2d323032322d434e3f513f3d31422429413d304540243f3d0d0a203d3f49534f2d323032322d434e3f513f3d30413d31422429413f3d0d0a203d3f49534f2d323032322d434e3f513f40242826282640243d30463f3d0d0a203d3f49534f2d323032322d434e3f513f3d30413f3d
533a203d3f49534f2d323032322d434e3f513f413d304556503d30463f3d0d0a203d3f49534f2d323032322d434e3f513f413d31422429413d30453f3d0d0a203d3f49534f2d323032322d434e3f513f3d31422429413d304556503f3d
cells: d0ceeac723bbbad8c47ca264ecd584d9
