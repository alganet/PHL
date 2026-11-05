--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_check_encoding() on an array checks its keys and refuses objects
--FILE--
<?php
class Label { public function __toString(): string { return 'label'; } }
// mb_check_encoding() on an array checks every string KEY as well as every
// value, nested arrays included; scalars pass as they stand, and an object or
// a resource is no text, so it fails.
$bad = "caf\xC3";   // a truncated UTF-8 sequence
$cases = [
    'bad key' => [$bad => 'value'],
    'bad nested key' => ['outer' => [$bad => 1]],
    'bad value' => ['k' => $bad],
    'scalars' => [3 => 'ok', 'f' => 1.5, 'n' => null, 'b' => false],
    'Stringable' => [new Label],
    'resource' => [STDERR],
    'all good' => ['clé' => ['déjà' => 'vu']],
];
foreach ($cases as $label => $value) {
    echo $label, ": ", var_export(mb_check_encoding($value, 'UTF-8'), true), "\n";
}
// a byte-per-character encoding takes the same key
var_dump(mb_check_encoding([$bad => 1], '8bit'));
--EXPECT--
bad key: false
bad nested key: false
bad value: false
scalars: true
Stringable: false
resource: false
all good: true
bool(true)
