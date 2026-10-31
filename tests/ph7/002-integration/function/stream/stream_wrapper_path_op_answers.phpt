--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A userland wrapper's path operations succeed only on a boolean true
--FILE--
<?php
/* unlink(), rename(), mkdir(), rmdir() and stream_metadata() (touch, chmod,
 * chown, chgrp and their l- forms) take a BOOL answer from a userland wrapper
 * and nothing else: true succeeds, and 1, "yes" or null is a failure, silently.
 * Each builds an instance of its own, destroyed once the call returns. */
set_error_handler(function ($n, $s) { echo "  ERR[$n] $s\n"; return true; });
class W { public $context; static $ans = true;
  function __destruct() { echo "[destruct]"; }
  function stream_metadata($p, $o, $v) { echo "[metadata ", json_encode([$p, $o, $v]), "]"; return self::$ans; }
  function mkdir($p, $m, $o) { echo "[mkdir ", json_encode([$p, $m, $o]), "]"; return self::$ans; }
  function rmdir($p, $o) { echo "[rmdir ", json_encode([$p, $o]), "]"; return self::$ans; }
  function rename($a, $b) { echo "[rename ", json_encode([$a, $b]), "]"; return self::$ans; }
  function unlink($p) { echo "[unlink $p]"; return self::$ans; } }
class Bare { public $context; }
stream_wrapper_register('ww', 'W'); stream_wrapper_register('w2', 'W'); stream_wrapper_register('bare', 'Bare');
$ops = [
 'touch' => fn() => touch('ww://a'), 'touch t' => fn() => touch('ww://a', 100), 'touch t a' => fn() => touch('ww://a', 100, 200),
 'chmod' => fn() => chmod('ww://a', 0644), 'chown name' => fn() => chown('ww://a', 'root'), 'chown id' => fn() => chown('ww://a', 0),
 'chgrp name' => fn() => chgrp('ww://a', 'root'), 'chgrp id' => fn() => chgrp('ww://a', 5), 'lchown' => fn() => lchown('ww://a', 1), 'lchgrp' => fn() => lchgrp('ww://a', 'g'),
 'mkdir' => fn() => mkdir('ww://d'), 'mkdir r' => fn() => mkdir('ww://d', 0700, true), 'mkdir ctx' => fn() => mkdir('ww://d', 0777, false, stream_context_create()),
 'rmdir' => fn() => rmdir('ww://d'), 'rename' => fn() => rename('ww://a', 'ww://b'), 'rename across' => fn() => rename('ww://a', 'w2://b'),
 'rename to plain' => fn() => rename('ww://a', '/tmp/x'), 'unlink' => fn() => unlink('ww://a'),
];
foreach ([true, false, 1, 'yes', null] as $a) { W::$ans = $a; echo "== ", json_encode($a), "\n"; foreach ($ops as $k => $f) { echo "$k: "; try { var_dump($f()); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } } }
echo "== bare\n"; foreach (['touch' => fn() => touch('bare://a'), 'chmod' => fn() => chmod('bare://a', 1), 'mkdir' => fn() => mkdir('bare://d'), 'rmdir' => fn() => rmdir('bare://d'), 'rename' => fn() => rename('bare://a', 'bare://b'), 'unlink' => fn() => unlink('bare://a')] as $k => $f) { echo "$k: "; var_dump($f()); }
--EXPECT--
== true
touch: [metadata ["ww:\/\/a",1,[]]][destruct]bool(true)
touch t: [metadata ["ww:\/\/a",1,[100,100]]][destruct]bool(true)
touch t a: [metadata ["ww:\/\/a",1,[100,200]]][destruct]bool(true)
chmod: [metadata ["ww:\/\/a",6,420]][destruct]bool(true)
chown name: [metadata ["ww:\/\/a",2,"root"]][destruct]bool(true)
chown id: [metadata ["ww:\/\/a",3,0]][destruct]bool(true)
chgrp name: [metadata ["ww:\/\/a",4,"root"]][destruct]bool(true)
chgrp id: [metadata ["ww:\/\/a",5,5]][destruct]bool(true)
lchown: [metadata ["ww:\/\/a",3,1]][destruct]bool(true)
lchgrp: [metadata ["ww:\/\/a",4,"g"]][destruct]bool(true)
mkdir: [mkdir ["ww:\/\/d",511,8]][destruct]bool(true)
mkdir r: [mkdir ["ww:\/\/d",448,9]][destruct]bool(true)
mkdir ctx: [mkdir ["ww:\/\/d",511,8]][destruct]bool(true)
rmdir: [rmdir ["ww:\/\/d",8]][destruct]bool(true)
rename: [rename ["ww:\/\/a","ww:\/\/b"]][destruct]bool(true)
rename across:   ERR[2] rename(): Cannot rename a file across wrapper types
bool(false)
rename to plain:   ERR[2] rename(): Cannot rename a file across wrapper types
bool(false)
unlink: [unlink ww://a][destruct]bool(true)
== false
touch: [metadata ["ww:\/\/a",1,[]]][destruct]bool(false)
touch t: [metadata ["ww:\/\/a",1,[100,100]]][destruct]bool(false)
touch t a: [metadata ["ww:\/\/a",1,[100,200]]][destruct]bool(false)
chmod: [metadata ["ww:\/\/a",6,420]][destruct]bool(false)
chown name: [metadata ["ww:\/\/a",2,"root"]][destruct]bool(false)
chown id: [metadata ["ww:\/\/a",3,0]][destruct]bool(false)
chgrp name: [metadata ["ww:\/\/a",4,"root"]][destruct]bool(false)
chgrp id: [metadata ["ww:\/\/a",5,5]][destruct]bool(false)
lchown: [metadata ["ww:\/\/a",3,1]][destruct]bool(false)
lchgrp: [metadata ["ww:\/\/a",4,"g"]][destruct]bool(false)
mkdir: [mkdir ["ww:\/\/d",511,8]][destruct]bool(false)
mkdir r: [mkdir ["ww:\/\/d",448,9]][destruct]bool(false)
mkdir ctx: [mkdir ["ww:\/\/d",511,8]][destruct]bool(false)
rmdir: [rmdir ["ww:\/\/d",8]][destruct]bool(false)
rename: [rename ["ww:\/\/a","ww:\/\/b"]][destruct]bool(false)
rename across:   ERR[2] rename(): Cannot rename a file across wrapper types
bool(false)
rename to plain:   ERR[2] rename(): Cannot rename a file across wrapper types
bool(false)
unlink: [unlink ww://a][destruct]bool(false)
== 1
touch: [metadata ["ww:\/\/a",1,[]]][destruct]bool(false)
touch t: [metadata ["ww:\/\/a",1,[100,100]]][destruct]bool(false)
touch t a: [metadata ["ww:\/\/a",1,[100,200]]][destruct]bool(false)
chmod: [metadata ["ww:\/\/a",6,420]][destruct]bool(false)
chown name: [metadata ["ww:\/\/a",2,"root"]][destruct]bool(false)
chown id: [metadata ["ww:\/\/a",3,0]][destruct]bool(false)
chgrp name: [metadata ["ww:\/\/a",4,"root"]][destruct]bool(false)
chgrp id: [metadata ["ww:\/\/a",5,5]][destruct]bool(false)
lchown: [metadata ["ww:\/\/a",3,1]][destruct]bool(false)
lchgrp: [metadata ["ww:\/\/a",4,"g"]][destruct]bool(false)
mkdir: [mkdir ["ww:\/\/d",511,8]][destruct]bool(false)
mkdir r: [mkdir ["ww:\/\/d",448,9]][destruct]bool(false)
mkdir ctx: [mkdir ["ww:\/\/d",511,8]][destruct]bool(false)
rmdir: [rmdir ["ww:\/\/d",8]][destruct]bool(false)
rename: [rename ["ww:\/\/a","ww:\/\/b"]][destruct]bool(false)
rename across:   ERR[2] rename(): Cannot rename a file across wrapper types
bool(false)
rename to plain:   ERR[2] rename(): Cannot rename a file across wrapper types
bool(false)
unlink: [unlink ww://a][destruct]bool(false)
== "yes"
touch: [metadata ["ww:\/\/a",1,[]]][destruct]bool(false)
touch t: [metadata ["ww:\/\/a",1,[100,100]]][destruct]bool(false)
touch t a: [metadata ["ww:\/\/a",1,[100,200]]][destruct]bool(false)
chmod: [metadata ["ww:\/\/a",6,420]][destruct]bool(false)
chown name: [metadata ["ww:\/\/a",2,"root"]][destruct]bool(false)
chown id: [metadata ["ww:\/\/a",3,0]][destruct]bool(false)
chgrp name: [metadata ["ww:\/\/a",4,"root"]][destruct]bool(false)
chgrp id: [metadata ["ww:\/\/a",5,5]][destruct]bool(false)
lchown: [metadata ["ww:\/\/a",3,1]][destruct]bool(false)
lchgrp: [metadata ["ww:\/\/a",4,"g"]][destruct]bool(false)
mkdir: [mkdir ["ww:\/\/d",511,8]][destruct]bool(false)
mkdir r: [mkdir ["ww:\/\/d",448,9]][destruct]bool(false)
mkdir ctx: [mkdir ["ww:\/\/d",511,8]][destruct]bool(false)
rmdir: [rmdir ["ww:\/\/d",8]][destruct]bool(false)
rename: [rename ["ww:\/\/a","ww:\/\/b"]][destruct]bool(false)
rename across:   ERR[2] rename(): Cannot rename a file across wrapper types
bool(false)
rename to plain:   ERR[2] rename(): Cannot rename a file across wrapper types
bool(false)
unlink: [unlink ww://a][destruct]bool(false)
== null
touch: [metadata ["ww:\/\/a",1,[]]][destruct]bool(false)
touch t: [metadata ["ww:\/\/a",1,[100,100]]][destruct]bool(false)
touch t a: [metadata ["ww:\/\/a",1,[100,200]]][destruct]bool(false)
chmod: [metadata ["ww:\/\/a",6,420]][destruct]bool(false)
chown name: [metadata ["ww:\/\/a",2,"root"]][destruct]bool(false)
chown id: [metadata ["ww:\/\/a",3,0]][destruct]bool(false)
chgrp name: [metadata ["ww:\/\/a",4,"root"]][destruct]bool(false)
chgrp id: [metadata ["ww:\/\/a",5,5]][destruct]bool(false)
lchown: [metadata ["ww:\/\/a",3,1]][destruct]bool(false)
lchgrp: [metadata ["ww:\/\/a",4,"g"]][destruct]bool(false)
mkdir: [mkdir ["ww:\/\/d",511,8]][destruct]bool(false)
mkdir r: [mkdir ["ww:\/\/d",448,9]][destruct]bool(false)
mkdir ctx: [mkdir ["ww:\/\/d",511,8]][destruct]bool(false)
rmdir: [rmdir ["ww:\/\/d",8]][destruct]bool(false)
rename: [rename ["ww:\/\/a","ww:\/\/b"]][destruct]bool(false)
rename across:   ERR[2] rename(): Cannot rename a file across wrapper types
bool(false)
rename to plain:   ERR[2] rename(): Cannot rename a file across wrapper types
bool(false)
unlink: [unlink ww://a][destruct]bool(false)
== bare
touch:   ERR[2] touch(): Bare::stream_metadata is not implemented!
bool(false)
chmod:   ERR[2] chmod(): Bare::stream_metadata is not implemented!
bool(false)
mkdir:   ERR[2] mkdir(): Bare::mkdir is not implemented!
bool(false)
rmdir:   ERR[2] rmdir(): Bare::rmdir is not implemented!
bool(false)
rename:   ERR[2] rename(): Bare::rename is not implemented!
bool(false)
unlink:   ERR[2] unlink(): Bare::unlink is not implemented!
bool(false)
