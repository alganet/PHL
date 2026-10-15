--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
filter_input() reads the request arrays as they were when the script started
--DESCRIPTION--
php's filter extension keeps its own copy of each request array, so a write to
$_GET, $_SERVER, $_ENV (or unsetting one) never reaches filter_input(),
filter_has_var() or filter_input_array(). Its $_SERVER copy in the CLI holds
only the five script keys: not the environment, the request time or argv/argc.
--FILE--
<?php
$keys = array_keys(filter_input_array(INPUT_SERVER, FILTER_UNSAFE_RAW) ?? []);
sort($keys);
echo json_encode($keys), "\n";
var_dump(filter_input(INPUT_SERVER, 'argc'), filter_has_var(INPUT_SERVER, 'argv'));
var_dump(filter_has_var(INPUT_SERVER, 'REQUEST_TIME'), isset($_SERVER['REQUEST_TIME']));
$self = filter_input(INPUT_SERVER, 'PHP_SELF');
$_SERVER['PHP_SELF'] = 'rewritten';
$_SERVER['ADDED'] = 'x';
var_dump(filter_input(INPUT_SERVER, 'PHP_SELF') === $self, filter_has_var(INPUT_SERVER, 'ADDED'));
$_GET['g'] = '1'; $_POST['p'] = '2'; $_COOKIE['c'] = '3'; $_ENV['PHLT_E'] = '4';
var_dump(filter_input(INPUT_GET, 'g'), filter_has_var(INPUT_POST, 'p'), filter_input(INPUT_COOKIE, 'c'));
var_dump(filter_input(INPUT_ENV, 'PHLT_E'), filter_input_array(INPUT_GET));
unset($_SERVER);
var_dump(filter_input(INPUT_SERVER, 'PHP_SELF') === $self);
--EXPECT--
["DOCUMENT_ROOT","PATH_TRANSLATED","PHP_SELF","SCRIPT_FILENAME","SCRIPT_NAME"]
NULL
bool(false)
bool(false)
bool(true)
bool(true)
bool(false)
NULL
bool(false)
NULL
NULL
NULL
bool(true)
