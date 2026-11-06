--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A DSN refusal names the door that was called, connect or the constructor
--EXTENSIONS--
pdo_sqlite
--FILE--
<?php
$calls = [
    'new PDO'              => fn($dsn) => new PDO($dsn),
    'PDO::connect'         => fn($dsn) => PDO::connect($dsn),
    'Pdo\Sqlite::connect'  => fn($dsn) => Pdo\Sqlite::connect($dsn),
];
foreach ($calls as $label => $call) {
    foreach (['no-colon-here', 'nosuchdriver:x'] as $dsn) {
        try {
            $call($dsn);
            echo $label, ": connected\n";
        } catch (PDOException $e) {
            echo $label, ': ', $e->getMessage(), "\n";
        }
    }
}
?>
--EXPECT--
new PDO: PDO::__construct(): Argument #1 ($dsn) must be a valid data source name
new PDO: could not find driver
PDO::connect: PDO::connect(): Argument #1 ($dsn) must be a valid data source name
PDO::connect: could not find driver
Pdo\Sqlite::connect: PDO::connect(): Argument #1 ($dsn) must be a valid data source name
Pdo\Sqlite::connect: could not find driver
