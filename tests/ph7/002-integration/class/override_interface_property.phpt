--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property's #[\Override] is satisfied by an interface property, through the class's ancestors and extended interfaces
--FILE--
<?php
interface HasName { public string $name { get; } }
interface Named extends HasName {}
abstract class Base implements Named {}
class Person extends Base {
    #[\Override]
    public string $name = 'p';
}
final class Promoted implements HasName {
    public function __construct(#[\Override] public string $name = 'q') {}
}
$anon = new class implements Named { #[\Override] public string $name = 'r'; };
echo (new Person)->name, (new Promoted)->name, $anon->name, "\n";

--EXPECT--
pqr
