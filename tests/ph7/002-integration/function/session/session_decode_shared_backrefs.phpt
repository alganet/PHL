--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A session's variables are decoded with one back-reference numbering: a later variable's r:n names an earlier object and its R:n binds to an earlier variable, read back from the store and through session_decode()
--INI--
session.use_cookies=0
session.gc_probability=0
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
ob_start();
$dir = __DIR__ . '/session_decode_shared_backrefs.d';
@mkdir($dir);
session_save_path($dir);
session_id('sharedrefs1');
session_start();
$user = new stdClass;
$user->name = 'ann';
$_SESSION['user'] = $user;
$_SESSION['owner'] = $user;           // the same object twice: r:n
$list = [1, 2];
$_SESSION['list'] = &$list;
$_SESSION['alias'] = &$list;          // a reference to another variable: R:n
echo session_encode(), "\n";
session_write_close();
unset($_SESSION);
session_start();                      // read back from the store
var_dump($_SESSION['user'] === $_SESSION['owner']);
$_SESSION['alias'][] = 3;
var_dump($_SESSION['list']);
var_dump(session_decode('a|O:8:"stdClass":0:{}b|r:1;c|i:5;d|R:3;'));
var_dump($_SESSION['a'] === $_SESSION['b']);
$_SESSION['d'] = 6;
var_dump($_SESSION['c']);
session_destroy();
@rmdir($dir);
ob_end_flush();
?>
--EXPECT--
user|O:8:"stdClass":1:{s:4:"name";s:3:"ann";}owner|r:1;list|a:2:{i:0;i:1;i:1;i:2;}alias|R:4;
bool(true)
array(3) {
  [0]=>
  int(1)
  [1]=>
  int(2)
  [2]=>
  int(3)
}
bool(true)
bool(true)
int(6)
