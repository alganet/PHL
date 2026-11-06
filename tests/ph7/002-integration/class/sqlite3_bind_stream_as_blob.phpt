--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stream bound as an SQLite3 blob is its contents
--FILE--
<?php
// A stream bound as SQLITE3_BLOB is its CONTENTS, read from where the stream
// stands to its end -- an empty or exhausted one binds NULL. Bound as text
// it is still the resource's string form.
$db = new SQLite3(':memory:');
$db->exec('CREATE TABLE t (id INT, data BLOB)');
$insert = $db->prepare('INSERT INTO t VALUES (?, ?)');

$whole = fopen('php://memory', 'w+');
fwrite($whole, "png\0bytes");
rewind($whole);
$tail = fopen('php://memory', 'w+');
fwrite($tail, 'headerBODY');
fseek($tail, 6);
$empty = fopen('php://memory', 'w+');

$cases = [1 => [$whole, SQLITE3_BLOB], 2 => [$tail, SQLITE3_BLOB], 3 => [$empty, SQLITE3_BLOB]];
foreach ($cases as $id => [$stream, $type]) {
    $insert->reset();
    $insert->bindValue(1, $id);
    $insert->bindValue(2, $stream, $type);
    $insert->execute();
}
// bindParam reads the stream when the statement runs
$late = fopen('php://memory', 'w+');
$insert->reset();
$insert->bindValue(1, 4);
$insert->bindParam(2, $late, SQLITE3_BLOB);
fwrite($late, 'written after binding');
rewind($late);
$insert->execute();

$rows = $db->query('SELECT id, hex(data), typeof(data) FROM t ORDER BY id');
while ($row = $rows->fetchArray(SQLITE3_NUM)) {
    echo implode(' ', $row), "\n";
}
var_dump(feof($whole));
--EXPECT--
1 706E67006279746573 blob
2 424F4459 blob
3  null
4 7772697474656E2061667465722062696E64696E67 blob
bool(true)
