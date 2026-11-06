--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PDO::setAttribute() checks the value type an int or bool attribute takes
--EXTENSIONS--
pdo_sqlite
--FILE--
<?php
$db = new PDO('sqlite::memory:');
$attrs = [
    'ERRMODE' => PDO::ATTR_ERRMODE,
    'CASE' => PDO::ATTR_CASE,
    'ORACLE_NULLS' => PDO::ATTR_ORACLE_NULLS,
    'TIMEOUT' => PDO::ATTR_TIMEOUT,
    'STRINGIFY_FETCHES' => PDO::ATTR_STRINGIFY_FETCHES,
    'EXTENDED_RESULT_CODES' => Pdo\Sqlite::ATTR_EXTENDED_RESULT_CODES,
    'TRANSACTION_MODE' => Pdo\Sqlite::ATTR_TRANSACTION_MODE,
];
$values = [null, '1', ' 2 ', '1.5', 'many', 2.0, false, [], new ArrayObject()];
foreach ($attrs as $name => $attr) {
    $row = [];
    foreach ($values as $value) {
        try {
            $row[] = var_export($db->setAttribute($attr, $value), true);
        } catch (TypeError $e) {
            $row[] = substr($e->getMessage(), strrpos($e->getMessage(), ', ') + 2);
        } catch (ValueError $e) {
            $row[] = 'ValueError';
        }
        $db->setAttribute(PDO::ATTR_ERRMODE, PDO::ERRMODE_EXCEPTION);
        $db->setAttribute(PDO::ATTR_CASE, PDO::CASE_NATURAL);
    }
    echo $name, ': ', implode(' | ', $row), "\n";
}

// a timeout in seconds is the driver's own attribute
var_dump($db->setAttribute(PDO::ATTR_TIMEOUT, 3));
?>
--EXPECT--
ERRMODE: null given | true | true | string given | string given | float given | true | array given | ArrayObject given
CASE: null given | true | true | string given | string given | float given | true | array given | ArrayObject given
ORACLE_NULLS: null given | true | true | string given | string given | float given | true | array given | ArrayObject given
TIMEOUT: null given | true | true | string given | string given | float given | true | array given | ArrayObject given
STRINGIFY_FETCHES: null given | string given | string given | string given | string given | float given | true | array given | ArrayObject given
EXTENDED_RESULT_CODES: null given | true | true | string given | string given | float given | true | array given | ArrayObject given
TRANSACTION_MODE: null given | true | true | string given | string given | float given | true | array given | ArrayObject given
bool(true)
