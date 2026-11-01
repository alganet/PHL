--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
class_alias() onto a taken name warns with the aliased class's kind
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
interface Shape {}
trait Mixin {}
enum Color { case Red; }
class Taken {}
foreach (['Shape', 'Mixin', 'Color', 'stdClass'] as $c) {
    var_dump(class_alias($c, 'Taken'));
}

--EXPECTF--

Warning: Cannot redeclare interface Taken (previously declared in %s:2) in %s on line 7
bool(false)

Warning: Cannot redeclare trait Taken (previously declared in %s:3) in %s on line 7
bool(false)

Warning: Cannot redeclare enum Taken (previously declared in %s:4) in %s on line 7
bool(false)

Warning: Cannot redeclare class Taken in %s on line 7
bool(false)
