--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An enum's own cases(), from() and tryFrom() win over a trait's
--FILE--
<?php
trait Lister { public static function cases(): array { return []; } }
trait Maker { public static function from($v): static { return self::A; } public function hello() { return "hi"; } }
trait Other { public static function from($v) { return "trait from"; } }
enum Pure { use Lister; case One; case Two; }
enum Backed: int { use Maker; case A = 1; case B = 2; }
enum Plain { use Other; case X; }
echo count(Pure::cases()), "\n";
echo Backed::from(2)->name, " ", Backed::B->hello(), "\n";
echo Plain::from(1), "\n";
--EXPECT--
2
B hi
trait from
