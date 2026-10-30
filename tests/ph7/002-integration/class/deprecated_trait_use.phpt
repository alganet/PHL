--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Using a #[\Deprecated] trait raises E_USER_DEPRECATED where the class links
--FILE--
<?php
set_error_handler(function ($no, $msg, $file, $line) {
    echo "[$no] $msg @$line\n";
    return true;
});
#[Deprecated]
trait Plain {}
#[Deprecated("use NewTrait instead")]
trait WithMessage {}
#[Deprecated(since: "2.0")]
trait WithSince {}
#[Deprecated("gone soon", "3.1")]
trait WithBoth {}
trait Fine {}

class A { use Plain; }
class B extends A { use WithMessage, Fine; }
class C {
    use WithSince;
    use WithBoth;
}
$o = new class { use Plain; };
echo "done\n";
?>
--EXPECT--
[16384] Trait Plain used by A is deprecated @16
[16384] Trait WithMessage used by B is deprecated, use NewTrait instead @17
[16384] Trait WithSince used by C is deprecated since 2.0 @18
[16384] Trait WithBoth used by C is deprecated since 3.1, gone soon @18
[16384] Trait Plain used by class@anonymous is deprecated @22
done
