--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PDO sqlite quote() refuses a NUL byte by the connection's error mode
--EXTENSIONS--
pdo_sqlite
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$modes = ['silent' => PDO::ERRMODE_SILENT, 'warning' => PDO::ERRMODE_WARNING, 'exception' => PDO::ERRMODE_EXCEPTION];
foreach ($modes as $name => $mode) {
    echo "-- $name\n";
    $db = new PDO('sqlite::memory:', null, null, [PDO::ATTR_ERRMODE => $mode]);
    try {
        var_dump($db->quote("left\0right"));
        var_dump($db->errorCode());
    } catch (PDOException $e) {
        echo get_class($e), ': ', $e->getMessage(), "\n";
    }
    // a string without one is quoted as usual
    var_dump($db->quote("it's"));
}
?>
--EXPECTF--
-- silent
bool(false)
string(5) "00000"
string(7) "'it''s'"
-- warning

Warning: PDO::quote(): SQLite PDO::quote does not support null bytes in %s on line 7
bool(false)
string(5) "00000"
string(7) "'it''s'"
-- exception
PDOException: SQLite PDO::quote does not support null bytes
string(7) "'it''s'"
