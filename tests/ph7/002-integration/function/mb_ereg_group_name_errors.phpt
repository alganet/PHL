--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An mbregex pattern with a bad group name or reference is refused in Oniguruma's words, naming the name
--FILE--
<?php
foreach (['(?<0>a)', '(?<1a>a)', '(?<>a)', '(?<a', '(?<a>a)\k<b>', '(?<a>a)\k<>', '(?<a>a)\k<1>', '(?<a>a)\g<b>', "(?'0'a)", '(?<é>a)', '(?<_a>a)', '\k<a>', '(?<a>a)\k<a'] as $p) {
    echo str_pad($p, 16), ' ';
    $r = @mb_ereg($p, 'aa');
    echo var_export($r, true), ' ', error_get_last()['message'] ?? '', "\n";
    error_clear_last();
}
--EXPECT--
(?<0>a)          false mb_ereg(): mbregex compile err: invalid group name <0>
(?<1a>a)         false mb_ereg(): mbregex compile err: invalid group name <1a>
(?<>a)           false mb_ereg(): mbregex compile err: group name is empty
(?<a             false mb_ereg(): mbregex compile err: invalid group name <a>
(?<a>a)\k<b>     false mb_ereg(): mbregex compile err: undefined name <b> reference
(?<a>a)\k<>      false mb_ereg(): mbregex compile err: group name is empty
(?<a>a)\k<1>     false mb_ereg(): mbregex compile err: numbered backref/call is not allowed. (use name)
(?<a>a)\g<b>     false mb_ereg(): mbregex compile err: undefined name <b> reference
(?'0'a)          false mb_ereg(): mbregex compile err: invalid group name <0>
(?<é>a)         true 
(?<_a>a)         true 
\k<a>            false mb_ereg(): mbregex compile err: undefined name <a> reference
(?<a>a)\k<a      false mb_ereg(): mbregex compile err: invalid group name <a>
