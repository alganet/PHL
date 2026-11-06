--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A callback that threw during an earlier PDO verb does not stop later callbacks
--EXTENSIONS--
pdo_sqlite
--FILE--
<?php
$db = new Pdo\Sqlite('sqlite::memory:');
$db->exec("CREATE TABLE fruit (name)");
$db->exec("INSERT INTO fruit VALUES ('pear'), ('fig'), ('kiwi')");

$db->createCollation('PICKY', function ($a, $b) {
    throw new RuntimeException('cannot compare');
});
try {
    $db->query("SELECT name FROM fruit ORDER BY name COLLATE PICKY");
} catch (RuntimeException $e) {
    echo 'caught: ', $e->getMessage(), "\n";
}

// every callback after it still runs
$asked = 0;
$db->setAuthorizer(function (int $action) use (&$asked) {
    $asked++;
    return Pdo\Sqlite::OK;
});
var_dump($db->query("SELECT COUNT(*) FROM fruit")->fetchColumn());
var_dump($asked > 0);
$db->setAuthorizer(null);

$db->createFunction('shout', fn($s) => strtoupper($s));
var_dump($db->query("SELECT shout(name) FROM fruit ORDER BY name")->fetchAll(PDO::FETCH_COLUMN));
echo "still running\n";
?>
--EXPECT--
caught: cannot compare
int(3)
bool(true)
array(3) {
  [0]=>
  string(3) "FIG"
  [1]=>
  string(4) "KIWI"
  [2]=>
  string(4) "PEAR"
}
still running
