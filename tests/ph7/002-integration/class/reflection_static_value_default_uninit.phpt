--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
getStaticPropertyValue() answers its default for an uninitialized typed static
--FILE--
<?php
class Settings {
    private static int $limit;
    private static ?string $label;
    public static array $set = ['a'];
}
$rc = new ReflectionClass(Settings::class);
var_dump($rc->getStaticPropertyValue('limit', 10));
var_dump($rc->getStaticPropertyValue('label', null));
var_dump($rc->getStaticPropertyValue('set', 'unused'));
var_dump($rc->getStaticPropertyValue('missing', 'fallback'));
try {
    $rc->getStaticPropertyValue('limit');
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
?>
--EXPECT--
int(10)
NULL
array(1) {
  [0]=>
  string(1) "a"
}
string(8) "fallback"
Typed property Settings::$limit must not be accessed before initialization
