--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stream bound as PDO::PARAM_LOB stores the rest of the stream
--SKIPIF--
<?php if (!extension_loaded("pdo_sqlite")) echo "skip needs pdo_sqlite"; ?>
--FILE--
<?php
// A stream bound as PDO::PARAM_LOB is the rest of the stream, read from where
// it stands -- what stream_get_contents() would answer, read-ahead included.
$db = new PDO('sqlite::memory:');
$db->setAttribute(PDO::ATTR_ERRMODE, PDO::ERRMODE_EXCEPTION);
$db->exec('CREATE TABLE t (id INT, b BLOB)');
$s = $db->prepare('INSERT INTO t VALUES (?, ?)');
$f = fopen('php://memory', 'r+'); fwrite($f, 'test'); rewind($f);
$s->bindValue(1, 1, PDO::PARAM_INT); $s->bindValue(2, $f, PDO::PARAM_LOB); $s->execute();
$f2 = fopen('php://memory', 'r+'); fwrite($f2, 'abcdef'); fseek($f2, 2);
$s->bindValue(1, 2); $s->bindParam(2, $f2, PDO::PARAM_LOB); $s->execute();
$s->bindValue(1, 3); $s->bindValue(2, 'plain', PDO::PARAM_LOB); $s->execute();
$tmp = tempnam(sys_get_temp_dir(), 'lob'); file_put_contents($tmp, "line1\nline2\nline3\n");
$f4 = fopen($tmp, 'r'); fgets($f4);
$s->bindValue(1, 4); $s->bindValue(2, $f4, PDO::PARAM_LOB); $s->execute();
$s->bindValue(1, 5); $s->bindValue(2, $f4, PDO::PARAM_LOB); $s->execute();
foreach ($db->query('SELECT id, b, typeof(b) FROM t') as $r) { var_dump($r['id'], $r['b'], $r[2]); }
$q = $db->query('SELECT b FROM t WHERE id = 1'); $q->bindColumn(1, $lob, PDO::PARAM_LOB); $q->fetch(PDO::FETCH_BOUND);
var_dump(is_resource($lob) ? stream_get_contents($lob) : $lob);
fclose($f4); unlink($tmp);
--EXPECT--
int(1)
string(4) "test"
string(4) "blob"
int(2)
string(4) "cdef"
string(4) "blob"
int(3)
string(5) "plain"
string(4) "blob"
int(4)
string(12) "line2
line3
"
string(4) "blob"
int(5)
string(0) ""
string(4) "blob"
string(4) "test"
