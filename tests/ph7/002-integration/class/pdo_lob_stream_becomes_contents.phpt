--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stream bound as a PDO LOB is replaced by its contents when the statement runs
--EXTENSIONS--
pdo_sqlite
--FILE--
<?php
$db = new PDO('sqlite::memory:');
$db->exec('CREATE TABLE attachment (body BLOB)');
$stmt = $db->prepare('INSERT INTO attachment VALUES (?)');

$file = fopen('php://memory', 'w+');
fwrite($file, "first body");
rewind($file);
$stmt->bindParam(1, $file, PDO::PARAM_LOB);
$stmt->execute();
var_dump($file);
// the next run binds the contents again, not the drained stream
$stmt->execute();

$other = fopen('php://memory', 'w+');
fwrite($other, "second body");
rewind($other);
$stmt->bindValue(1, $other, PDO::PARAM_LOB);
$stmt->execute();
$stmt->execute();
var_dump(get_resource_type($other));

var_dump($db->query('SELECT body FROM attachment')->fetchAll(PDO::FETCH_COLUMN));
?>
--EXPECT--
string(10) "first body"
string(6) "stream"
array(4) {
  [0]=>
  string(10) "first body"
  [1]=>
  string(10) "first body"
  [2]=>
  string(11) "second body"
  [3]=>
  string(11) "second body"
}
