--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PDO converts a bound value to the parameter's type when it is bound and when it runs
--EXTENSIONS--
pdo_sqlite
--FILE--
<?php
class Name { public function __toString(): string { return 'Ada'; } }
class Faulty { public function __toString(): string { throw new LengthException('no name'); } }

$db = new PDO('sqlite::memory:');
$db->exec('CREATE TABLE person (name)');
$stmt = $db->prepare('INSERT INTO person VALUES (?)');

// at bind time: a string parameter makes the bound variable a string
foreach ([42, 2.5, true, new Name()] as $value) {
    $bound = $value;
    $stmt->bindParam(1, $bound);
    var_dump($bound);
}
$flag = true;
$stmt->bindParam(1, $flag, PDO::PARAM_INT);
var_dump($flag);
$count = 3;
$stmt->bindParam(1, $count, PDO::PARAM_BOOL);
var_dump($count);

// a __toString() that throws fails the bind
$bad = new Faulty();
try {
    $stmt->bindParam(1, $bad);
} catch (LengthException $e) {
    echo 'bind: ', $e->getMessage(), "\n";
}

// at execute time: a variable that became an object since is converted then,
// and a throw abandons the execute -- twice, as the variable stays an object
$late = 'first';
$stmt->bindParam(1, $late);
$late = new Faulty();
foreach ([1, 2] as $round) {
    try {
        $stmt->execute();
    } catch (LengthException $e) {
        echo "execute $round: ", $e->getMessage(), "\n";
    }
}
$late = new Name();
var_dump($stmt->execute(), $late);
var_dump($db->query('SELECT name FROM person')->fetchAll(PDO::FETCH_COLUMN));
?>
--EXPECT--
string(2) "42"
string(3) "2.5"
string(1) "1"
string(3) "Ada"
int(1)
bool(true)
bind: no name
execute 1: no name
execute 2: no name
bool(true)
string(3) "Ada"
array(1) {
  [0]=>
  string(3) "Ada"
}
