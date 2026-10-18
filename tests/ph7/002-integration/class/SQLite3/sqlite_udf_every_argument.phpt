--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A user-defined SQL function is handed every argument, in SQLite3 and Pdo\Sqlite alike
--FILE--
<?php
// A user-defined SQL function is handed every argument the query passes: php sets no
// cap of its own, and a variadic function may be called with dozens.
$scalar = function (...$a) { return count($a) . ':' . array_sum($a); };
$step = function ($ctx, $row, ...$a) { return ($ctx ?? 0) + array_sum($a); };
$final = function ($ctx, $rows) { return "$rows rows, $ctx"; };
$drivers = ['SQLite3' => function () { return new SQLite3(':memory:'); }];
if (class_exists('Pdo\Sqlite')) {
    $drivers['Pdo\Sqlite'] = function () { return new Pdo\Sqlite('sqlite::memory:'); };
}
foreach ($drivers as $name => $open) {
    $db = $open();
    $db->createFunction('f', $scalar, -1);
    $db->createAggregate('agg', $step, $final, -1);
    foreach ([16, 17, 40] as $n) {
        $args = implode(',', range(1, $n));
        $q = fn($sql) => $db instanceof SQLite3 ? $db->querySingle($sql) : $db->query($sql)->fetchColumn();
        echo "$name, $n arguments: ", $q("SELECT f($args)"), " | ", $q("SELECT agg($args) FROM (SELECT 1 UNION ALL SELECT 2)"), "\n";
    }
}
--EXPECT--
SQLite3, 16 arguments: 16:136 | 0 rows, 272
SQLite3, 17 arguments: 17:153 | 0 rows, 306
SQLite3, 40 arguments: 40:820 | 0 rows, 1640
Pdo\Sqlite, 16 arguments: 16:136 | 3 rows, 272
Pdo\Sqlite, 17 arguments: 17:153 | 3 rows, 306
Pdo\Sqlite, 40 arguments: 40:820 | 3 rows, 1640
