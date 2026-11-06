--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Pdo\Sqlite refuses a collation or authorizer answer that is not the int it needs
--EXTENSIONS--
pdo_sqlite
--FILE--
<?php
$db = new Pdo\Sqlite('sqlite::memory:');
$db->exec("CREATE TABLE word (w)");
$db->exec("INSERT INTO word VALUES ('beta'), ('alpha')");

$db->createCollation('LOOSE', fn($a, $b) => strcmp($a, $b) > 0 ? 'after' : 'before');
try {
    $db->query("SELECT w FROM word ORDER BY w COLLATE LOOSE");
} catch (TypeError $e) {
    echo get_class($e), ': ', $e->getMessage(), "\n";
}
$stmt = $db->prepare("SELECT w FROM word ORDER BY w COLLATE LOOSE");
try {
    $stmt->execute();
} catch (TypeError $e) {
    echo get_class($e), ': ', $e->getMessage(), "\n";
}

foreach (['yes', 2.0, 77] as $answer) {
    $db->setAuthorizer(fn() => $answer);
    try {
        $db->query("SELECT 1");
    } catch (Error $e) {
        echo get_class($e), ': ', $e->getMessage(), "\n";
    }
}
$db->setAuthorizer(fn() => Pdo\Sqlite::OK);
var_dump($db->query("SELECT 1")->fetchColumn());
?>
--EXPECT--
TypeError: PDO::query(): Return value of the collation callback must be of type int, string returned
TypeError: PDOStatement::execute(): Return value of the collation callback must be of type int, string returned
TypeError: PDO::query(): Return value of the authorizer callback must be of type int, string returned
TypeError: PDO::query(): Return value of the authorizer callback must be of type int, float returned
ValueError: PDO::query(): Return value of the authorizer callback must be one of Pdo\Sqlite::OK, Pdo\Sqlite::DENY, or Pdo\Sqlite::IGNORE
int(1)
