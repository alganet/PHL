--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unserialize() refuses a malformed enum case with php's warnings
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
enum Foo {
    case Bar;
    const Baz = Foo::Bar;
    const Q = 1;
}
class Cls { const Bar = 1; }
foreach (['E:7:"Foo:Bar";', 'E:7:"Foo:Baz";', 'E:5:"Foo:Q";', 'E:6:"FooBar";', 'E:7:"Bar:Baz";',
          'E:7:"Cls:Bar";', 'E:5:"Foo:B";', 'E:4:"Foo:";', 'E:1:":";', 'E:11:"Foo:Bar:Baz";',
          'a:1:{i:0;E:7:"Foo:Baz";}'] as $payload) {
    echo $payload, "\n";
    var_dump(unserialize($payload));
}
?>
--EXPECTF--
E:7:"Foo:Bar";
enum(Foo::Bar)
E:7:"Foo:Baz";

Warning: unserialize(): Foo::Baz is not an enum case in %s on line 12

Warning: unserialize(): Error at offset 14 of 14 bytes in %s on line 12
bool(false)
E:5:"Foo:Q";

Warning: unserialize(): Foo::Q is not an enum case in %s on line 12

Warning: unserialize(): Error at offset 12 of 12 bytes in %s on line 12
bool(false)
E:6:"FooBar";

Warning: unserialize(): Invalid enum name 'FooBar' (missing colon) in %s on line 12

Warning: unserialize(): Error at offset 0 of 13 bytes in %s on line 12
bool(false)
E:7:"Bar:Baz";

Warning: unserialize(): Class 'Bar' not found in %s on line 12

Warning: unserialize(): Error at offset 0 of 14 bytes in %s on line 12
bool(false)
E:7:"Cls:Bar";

Warning: unserialize(): Class 'Cls' is not an enum in %s on line 12

Warning: unserialize(): Error at offset 0 of 14 bytes in %s on line 12
bool(false)
E:5:"Foo:B";

Warning: unserialize(): Undefined constant Foo::B in %s on line 12

Warning: unserialize(): Error at offset 12 of 12 bytes in %s on line 12
bool(false)
E:4:"Foo:";

Warning: unserialize(): Undefined constant Foo:: in %s on line 12

Warning: unserialize(): Error at offset 11 of 11 bytes in %s on line 12
bool(false)
E:1:":";

Warning: unserialize(): Class '' not found in %s on line 12

Warning: unserialize(): Error at offset 0 of 8 bytes in %s on line 12
bool(false)
E:11:"Foo:Bar:Baz";

Warning: unserialize(): Undefined constant Foo::Bar:Baz in %s on line 12

Warning: unserialize(): Error at offset 19 of 19 bytes in %s on line 12
bool(false)
a:1:{i:0;E:7:"Foo:Baz";}

Warning: unserialize(): Foo::Baz is not an enum case in %s on line 12

Warning: unserialize(): Error at offset 23 of 24 bytes in %s on line 12
bool(false)
