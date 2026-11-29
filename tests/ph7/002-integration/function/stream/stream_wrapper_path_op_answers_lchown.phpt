--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A userland wrapper's lchown() and lchgrp() succeed only on a boolean true
--SKIPIF--
<?php if (!function_exists('lchown')) die('skip php has no lchown() or lchgrp() on Windows'); ?>
--FILE--
<?php
/* stream_wrapper_path_op_answers.phpt's l- forms, kept apart because Windows
 * has neither function: each reaches stream_metadata() (options 3 and 4) and
 * takes only a boolean true as success. */
set_error_handler(function ($n, $s) { echo "  ERR[$n] $s\n"; return true; });
class W { public $context; static $ans = true;
  function __destruct() { echo "[destruct]"; }
  function stream_metadata($p, $o, $v) { echo "[metadata ", json_encode([$p, $o, $v]), "]"; return self::$ans; } }
stream_wrapper_register('ww', 'W');
$ops = ['lchown' => fn() => lchown('ww://a', 1), 'lchgrp' => fn() => lchgrp('ww://a', 'g')];
foreach ([true, false, 1, 'yes', null] as $a) { W::$ans = $a; echo "== ", json_encode($a), "\n"; foreach ($ops as $k => $f) { echo "$k: "; try { var_dump($f()); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } } }
--EXPECT--
== true
lchown: [metadata ["ww:\/\/a",3,1]][destruct]bool(true)
lchgrp: [metadata ["ww:\/\/a",4,"g"]][destruct]bool(true)
== false
lchown: [metadata ["ww:\/\/a",3,1]][destruct]bool(false)
lchgrp: [metadata ["ww:\/\/a",4,"g"]][destruct]bool(false)
== 1
lchown: [metadata ["ww:\/\/a",3,1]][destruct]bool(false)
lchgrp: [metadata ["ww:\/\/a",4,"g"]][destruct]bool(false)
== "yes"
lchown: [metadata ["ww:\/\/a",3,1]][destruct]bool(false)
lchgrp: [metadata ["ww:\/\/a",4,"g"]][destruct]bool(false)
== null
lchown: [metadata ["ww:\/\/a",3,1]][destruct]bool(false)
lchgrp: [metadata ["ww:\/\/a",4,"g"]][destruct]bool(false)
