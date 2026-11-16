--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
getFunctions() and get_extension_funcs() name a namespaced function as declared
--FILE--
<?php
// php lists an extension's functions by their DECLARED names (function_name),
// so a namespaced one keeps its capital; only get_defined_functions() folds.
var_dump(array_keys((new ReflectionExtension('dom'))->getFunctions()));
var_dump(get_extension_funcs('dom'));
foreach ((new ReflectionExtension('dom'))->getFunctions() as $k => $r) echo $k, ' => ', $r->getName(), "\n";
var_dump(in_array('dom\import_simplexml', get_defined_functions()['internal']));
var_dump(function_exists('DOM\IMPORT_SIMPLEXML'));
--EXPECT--
array(2) {
  [0]=>
  string(20) "dom_import_simplexml"
  [1]=>
  string(20) "Dom\import_simplexml"
}
array(2) {
  [0]=>
  string(20) "dom_import_simplexml"
  [1]=>
  string(20) "Dom\import_simplexml"
}
dom_import_simplexml => dom_import_simplexml
Dom\import_simplexml => Dom\import_simplexml
bool(true)
bool(true)
