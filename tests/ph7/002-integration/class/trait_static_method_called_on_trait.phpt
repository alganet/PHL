--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A static method called on a trait no class composed runs, as one on a used trait does
--INI--
error_reporting=E_ALL & ~E_DEPRECATED
--FILE--
<?php
trait Lonely {
    public static function hello() { return 'hello from ' . self::class . '/' . static::class; }
    public function instanceOnly() { return 'instance'; }
    public static function __callStatic($name, $args) { return "__callStatic($name)"; }
}

echo Lonely::hello(), "\n";
echo Lonely::missing(), "\n";
try {
    Lonely::instanceOnly();
} catch (Error $e) {
    echo get_class($e), ': ', $e->getMessage(), "\n";
}

if (true) {
    // declared only now: until here no class had composed the trait
    class Host { use Lonely; }
}
echo Host::hello(), "\n";
echo Lonely::hello(), "\n";
?>
--EXPECT--
hello from Lonely/Lonely
__callStatic(missing)
Error: Non-static method Lonely::instanceOnly() cannot be called statically
hello from Host/Host
hello from Lonely/Lonely
