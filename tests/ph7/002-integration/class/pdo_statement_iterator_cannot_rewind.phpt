--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A PDOStatement's iterator cannot be rewound once it has moved
--EXTENSIONS--
pdo_sqlite
--FILE--
<?php
$db = new PDO('sqlite::memory:');
$db->exec('CREATE TABLE fruit(name); INSERT INTO fruit VALUES (\'fig\'), (\'kiwi\'), (\'lime\')');

$it = $db->query('SELECT name FROM fruit')->getIterator();
$it->rewind();
$it->rewind();
echo $it->current()['name'], "\n";
$it->next();
try {
    $it->rewind();
} catch (Error $e) {
    echo get_class($e), ': ', $e->getMessage(), "\n";
}
echo $it->current()['name'], "\n";

$wrapped = new IteratorIterator($db->query('SELECT name FROM fruit'));
echo iterator_count($wrapped), "\n";
try {
    iterator_count($wrapped);
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
?>
--EXPECT--
fig
Error: Iterator does not support rewinding
kiwi
3
Iterator does not support rewinding
