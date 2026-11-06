--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Fetching into an object hands an undeclared column to the class's __set
--EXTENSIONS--
pdo_sqlite
--FILE--
<?php
class Row {
    public $id;
    private $note = 'unset';
    public array $extra = [];
    public function __set($name, $value) { $this->extra[$name] = $value; }
    public function note() { return $this->note; }
}
class Strict {
    public function __set($name, $value) { throw new DomainException("no column $name"); }
}

$db = new PDO('sqlite::memory:');
$db->exec("CREATE TABLE item (id, note, colour, size)");
$db->exec("INSERT INTO item VALUES (7, 'fragile', 'red', 'L')");

$row = $db->query("SELECT * FROM item")->fetchObject(Row::class);
var_dump($row->id, $row->note(), $row->extra);

$rows = $db->query("SELECT * FROM item")->fetchAll(PDO::FETCH_CLASS, Row::class);
var_dump($rows[0]->extra);

$into = new Row();
$stmt = $db->query("SELECT colour FROM item");
$stmt->setFetchMode(PDO::FETCH_INTO, $into);
$stmt->fetch();
var_dump($into->extra);

// the first __set that throws ends the fetch with its exception
try {
    $db->query("SELECT * FROM item")->fetchObject(Strict::class);
} catch (DomainException $e) {
    echo $e->getMessage(), "\n";
}
echo "done\n";
?>
--EXPECT--
int(7)
string(7) "fragile"
array(2) {
  ["colour"]=>
  string(3) "red"
  ["size"]=>
  string(1) "L"
}
array(2) {
  ["colour"]=>
  string(3) "red"
  ["size"]=>
  string(1) "L"
}
array(1) {
  ["colour"]=>
  string(3) "red"
}
no column id
done
