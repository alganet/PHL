--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
connect() on a PDO subclass that is not the driver's class is refused
--EXTENSIONS--
pdo_sqlite
--FILE--
<?php
namespace App;

class Plain extends \PDO {}
class Driver extends \Pdo\Sqlite {}
final class Deeper extends Driver {}

foreach ([Plain::class, Driver::class, Deeper::class, \PDO::class] as $class) {
    try {
        $db = $class::connect('sqlite::memory:');
        echo $class, '::connect -> ', get_class($db), "\n";
    } catch (\PDOException $e) {
        echo $class, '::connect: ', $e->getMessage(), "\n";
    }
}

// the constructor stays the legacy door for any subclass
echo get_class(new Plain('sqlite::memory:')), "\n";

// a DSN that names no driver at all is refused as such first
try {
    Plain::connect('nosuchdriver:x');
} catch (\PDOException $e) {
    echo $e->getMessage(), "\n";
}
?>
--EXPECT--
App\Plain::connect: App\Plain::connect() cannot be used for connecting to the "sqlite" driver, either call Pdo\Sqlite::connect() or PDO::connect() instead
App\Driver::connect -> App\Driver
App\Deeper::connect -> App\Deeper
PDO::connect -> Pdo\Sqlite
App\Plain
could not find driver
