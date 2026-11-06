--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
inflate_add() uses the preset dictionary once and words its refusals
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
// A zlib stream compressed against a preset dictionary asks for it part way
// in. inflate_add() hands over the one inflate_init() was given -- once --
// and words both refusals itself.
$dict = 'lorem ipsum dolor sit amet consectetur';
$packed = deflate_add(deflate_init(ZLIB_ENCODING_DEFLATE, ['dictionary' => $dict]), 'dolor sit amet, lorem', ZLIB_FINISH);

var_dump(inflate_add(inflate_init(ZLIB_ENCODING_DEFLATE, ['dictionary' => $dict]), $packed));
var_dump(inflate_add(inflate_init(ZLIB_ENCODING_DEFLATE), $packed));

$wrong = inflate_init(ZLIB_ENCODING_DEFLATE, ['dictionary' => 'a different dictionary']);
var_dump(inflate_add($wrong, $packed));
// the mismatched dictionary is gone now: the next try finds none at all
var_dump(inflate_add($wrong, $packed));
--EXPECTF--
string(21) "dolor sit amet, lorem"

Warning: inflate_add(): Inflating this data requires a preset dictionary, please specify it in the options array of inflate_init() in %s on line 9
bool(false)

Warning: inflate_add(): Dictionary does not match expected dictionary (incorrect adler32 hash) in %s on line 12
bool(false)

Warning: inflate_add(): Inflating this data requires a preset dictionary, please specify it in the options array of inflate_init() in %s on line 14
bool(false)
