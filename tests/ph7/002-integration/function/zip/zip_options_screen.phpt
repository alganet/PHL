--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
addGlob() and addPattern() screen their options as php does, warning or refusing by option
--EXTENSIONS--
zip
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$dir = __DIR__; $z = new ZipArchive; $z->open(__DIR__ . '/zip_options_screen.zip', ZipArchive::CREATE);
$cases = [['remove_all_path' => 'yes'], ['comp_method' => '8'], ['comp_method' => 8, 'comp_flags' => 'x'], ['enc_method' => '1'],
  ['enc_method' => 0, 'enc_password' => 5], ['remove_path' => 5], ['remove_path' => ''], ['add_path' => []], ['add_path' => ''], ['flags' => '1'],
  ['add_path' => str_repeat('a', PHP_MAXPATHLEN)], ['remove_path' => str_repeat('a', PHP_MAXPATHLEN - 1)], ['add_path' => str_repeat('a', PHP_MAXPATHLEN - 1)]];
foreach ($cases as $o) {
  try { $r = $z->addGlob(__DIR__ . '/nomatch-*.none', 0, $o); echo json_encode(array_map(fn($v) => is_string($v) ? strlen($v) : $v, $o)), ' => ', var_export($r, true), "\n"; }
  catch (Throwable $e) { echo json_encode(array_map(fn($v) => is_string($v) ? strlen($v) : $v, $o)), ' => ', get_class($e), ': ', $e->getMessage(), "\n"; }
}
@unlink(__DIR__ . '/zip_options_screen.zip');
?>
--CLEAN--
<?php @unlink(__DIR__ . "/zip_options_screen.zip"); ?>
--EXPECTF--

Warning: ZipArchive::addGlob(): Option "remove_all_path" must be of type bool, string given in %s on line 7
{"remove_all_path":3} => array (
)

Warning: ZipArchive::addGlob(): Option "comp_method" must be of type int, string given in %s on line 7
{"comp_method":1} => array (
)

Warning: ZipArchive::addGlob(): Option "comp_flags" must be of type int, string given in %s on line 7
{"comp_method":8,"comp_flags":1} => array (
)

Warning: ZipArchive::addGlob(): Option "enc_method" must be of type int, string given in %s on line 7
{"enc_method":1} => array (
)
{"enc_method":0,"enc_password":5} => TypeError: Option "enc_password" must be of type string, int given
{"remove_path":5} => TypeError: Option "remove_path" must be of type string, int given
{"remove_path":0} => ValueError: Option "remove_path" must not be empty
{"add_path":[]} => TypeError: Option "add_path" must be of type string, array given
{"add_path":%d} => ValueError: Option "add_path" must not be empty
{"flags":1} => TypeError: Option "flags" must be of type int, string given
{"add_path":%d} => ValueError: Option "add_path" must be less than %d bytes
{"remove_path":%d} => array (
)
{"add_path":%d} => array (
)
