--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An uninitialized PDO object is refused under its own class name
--EXTENSIONS--
pdo_sqlite
--FILE--
<?php
class LazyDb extends PDO { public function __construct() {} }
class LazySqlite extends Pdo\Sqlite { public function __construct() {} }
class LazyStatement extends PDOStatement {}

$objects = [
    new LazyDb(),
    new LazySqlite(),
    (new ReflectionClass(Pdo\Sqlite::class))->newInstanceWithoutConstructor(),
];
foreach ($objects as $db) {
    foreach (['exec', 'quote'] as $method) {
        try {
            $db->$method('SELECT 1');
        } catch (Error $e) {
            echo $method, ': ', $e->getMessage(), "\n";
        }
    }
}
try {
    (new LazySqlite())->createFunction('f', 'strlen');
} catch (Error $e) {
    echo 'createFunction: ', $e->getMessage(), "\n";
}
$stmt = (new ReflectionClass(LazyStatement::class))->newInstanceWithoutConstructor();
try {
    $stmt->fetch();
} catch (Error $e) {
    echo 'fetch: ', $e->getMessage(), "\n";
}
?>
--EXPECT--
exec: LazyDb object is uninitialized
quote: LazyDb object is uninitialized
exec: LazySqlite object is uninitialized
quote: LazySqlite object is uninitialized
exec: Pdo\Sqlite object is uninitialized
quote: Pdo\Sqlite object is uninitialized
createFunction: LazySqlite object is uninitialized
fetch: LazyStatement object is uninitialized
