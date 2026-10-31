--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Using a class, interface or enum as a trait is a catchable Error where the class links
--FILE--
<?php
class NotATrait {}
interface AnInterface {}
enum AnEnum {}
trait Real {}
echo "code before the declarations runs\n";
foreach ([
    'class A1 { use NotATrait; }',
    'class A2 { use AnInterface; }',
    'class A3 { use AnEnum; }',
    'class A4 { use Real, NotATrait; }',
    'trait T1 { use NotATrait; }',
    'return new class { use NotATrait; };',
    'class A5 { use Missing; }',
] as $src) {
    try {
        eval($src);
        echo "declared\n";
    } catch (Error $e) {
        echo $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
code before the declarations runs
A1 cannot use NotATrait - it is not a trait
A2 cannot use AnInterface - it is not a trait
A3 cannot use AnEnum - it is not a trait
A4 cannot use NotATrait - it is not a trait
T1 cannot use NotATrait - it is not a trait
class@anonymous cannot use NotATrait - it is not a trait
Trait "Missing" not found
