--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A deprecated constant named in a deprecation message warns at php's line, and never for itself
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
#[\Deprecated]
const BARE2 = "bare";
class K {
    #[\Deprecated]
    const KB = "kb";
    #[\Deprecated(BARE2)]
    function m() {}
    #[\Deprecated(self::KB)]
    function n() {}
    #[\Deprecated(BARE2)]
    const KC = 1;
}

(new K)->m();
(new K)->n();
echo K::KC, "\n";

#[\Deprecated(SELF_NAMED)]
const SELF_NAMED = "names itself";
#[\Deprecated]
const BARE = "bare";
#[\Deprecated(BARE . "!")]
const CHAINED = 1;
echo SELF_NAMED, "\n", CHAINED, "\n";
set_error_handler(function (int $no, string $str) {
    throw new ErrorException($str, 0, $no);
});
foreach (['SELF_NAMED', 'CHAINED'] as $name) {
    try {
        constant($name);
        echo "no notice for $name\n";
    } catch (ErrorException $e) {
        echo "caught: ", $e->getMessage(), "\n";
    }
}
--EXPECTF--

Deprecated: Constant BARE2 is deprecated in %s on line 15

Deprecated: Method K::m() is deprecated, bare in %s on line 15

Deprecated: Constant K::KB is deprecated in %s on line 9

Deprecated: Method K::n() is deprecated, kb in %s on line 16

Deprecated: Constant BARE2 is deprecated in %s on line 17

Deprecated: Constant K::KC is deprecated, bare in %s on line 17
1

Deprecated: Constant SELF_NAMED is deprecated, names itself in %s on line 25
names itself

Deprecated: Constant BARE is deprecated in %s on line 25

Deprecated: Constant CHAINED is deprecated, bare! in %s on line 25
1
caught: Constant SELF_NAMED is deprecated, names itself
caught: Constant BARE is deprecated
