--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Pdo\Sqlite's callback doors give the engine's reason for a value that cannot be called
--EXTENSIONS--
pdo_sqlite
--FILE--
<?php
$db = new Pdo\Sqlite('sqlite::memory:');
$bad = [7, 2.5, false, new ArrayObject(), '', 'no_such_fn', [], ['NoSuchClass', 'm'], [new ArrayObject(), 'missing']];
foreach ($bad as $value) {
    foreach (['createFunction', 'createCollation'] as $door) {
        try {
            $db->$door('udf', $value);
        } catch (TypeError $e) {
            echo $door, ': ', substr($e->getMessage(), strpos($e->getMessage(), 'callback, ') + 10), "\n";
        }
    }
    try {
        $db->createAggregate('agg', 'strlen', $value);
    } catch (TypeError $e) {
        echo 'createAggregate: ', substr($e->getMessage(), strpos($e->getMessage(), '$finalize')), "\n";
    }
}
// the value given is left as it was
$keep = 42;
try { $db->createFunction('udf', $keep); } catch (TypeError $e) {}
var_dump($keep);
?>
--EXPECT--
createFunction: no array or string given
createCollation: no array or string given
createAggregate: $finalize) must be a valid callback, no array or string given
createFunction: no array or string given
createCollation: no array or string given
createAggregate: $finalize) must be a valid callback, no array or string given
createFunction: no array or string given
createCollation: no array or string given
createAggregate: $finalize) must be a valid callback, no array or string given
createFunction: no array or string given
createCollation: no array or string given
createAggregate: $finalize) must be a valid callback, no array or string given
createFunction: function "" not found or invalid function name
createCollation: function "" not found or invalid function name
createAggregate: $finalize) must be a valid callback, function "" not found or invalid function name
createFunction: function "no_such_fn" not found or invalid function name
createCollation: function "no_such_fn" not found or invalid function name
createAggregate: $finalize) must be a valid callback, function "no_such_fn" not found or invalid function name
createFunction: array callback must have exactly two members
createCollation: array callback must have exactly two members
createAggregate: $finalize) must be a valid callback, array callback must have exactly two members
createFunction: class "NoSuchClass" not found
createCollation: class "NoSuchClass" not found
createAggregate: $finalize) must be a valid callback, class "NoSuchClass" not found
createFunction: class ArrayObject does not have a method "missing"
createCollation: class ArrayObject does not have a method "missing"
createAggregate: $finalize) must be a valid callback, class ArrayObject does not have a method "missing"
int(42)
