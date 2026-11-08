--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An mbregex pattern that does not compile is refused once, in Oniguruma's words
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
foreach (['[', '(', ')', '*', '+a', '?', 'a{99999999}', '\\', '[z-a]', '(?z)', '[[:foo:]]', '[]', '[^]', '(?#', '[a-\\d]', '++a'] as $p) {
    var_dump(mb_ereg($p, 'abc'));
}
var_dump(mb_eregi('(', 'x'), mb_split(')', 'x'), mb_ereg_replace('[', '', 'x'));
--EXPECTF--

Warning: mb_ereg(): mbregex compile err: premature end of char-class in %s on line 3
bool(false)

Warning: mb_ereg(): mbregex compile err: end pattern with unmatched parenthesis in %s on line 3
bool(false)

Warning: mb_ereg(): mbregex compile err: unmatched close parenthesis in %s on line 3
bool(false)

Warning: mb_ereg(): mbregex compile err: target of repeat operator is not specified in %s on line 3
bool(false)

Warning: mb_ereg(): mbregex compile err: target of repeat operator is not specified in %s on line 3
bool(false)

Warning: mb_ereg(): mbregex compile err: target of repeat operator is not specified in %s on line 3
bool(false)

Warning: mb_ereg(): mbregex compile err: too big number for repeat range in %s on line 3
bool(false)

Warning: mb_ereg(): mbregex compile err: end pattern at escape in %s on line 3
bool(false)

Warning: mb_ereg(): mbregex compile err: empty range in char class in %s on line 3
bool(false)

Warning: mb_ereg(): mbregex compile err: undefined group option in %s on line 3
bool(false)

Warning: mb_ereg(): mbregex compile err: invalid POSIX bracket type in %s on line 3
bool(false)

Warning: mb_ereg(): mbregex compile err: empty char-class in %s on line 3
bool(false)

Warning: mb_ereg(): mbregex compile err: empty char-class in %s on line 3
bool(false)

Warning: mb_ereg(): mbregex compile err: end pattern in group in %s on line 3
bool(false)

Warning: mb_ereg(): mbregex compile err: char-class value at end of range in %s on line 3
bool(false)

Warning: mb_ereg(): mbregex compile err: target of repeat operator is not specified in %s on line 3
bool(false)

Warning: mb_eregi(): mbregex compile err: end pattern with unmatched parenthesis in %s on line 5

Warning: mb_split(): mbregex compile err: unmatched close parenthesis in %s on line 5

Warning: mb_ereg_replace(): mbregex compile err: premature end of char-class in %s on line 5
bool(false)
bool(false)
bool(false)
