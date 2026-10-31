--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A userland wrapper's dir_readdir answers are cast as php casts them
--FILE--
<?php
/* A userland wrapper's dir_readdir() ends the walk with ANY bool -- true as
 * well as false -- and every other answer is an entry, cast the way php casts
 * a value to a string: "" is an entry, 0 is "0", an array is "Array" with its
 * warning, and an object that cannot be a string is the Error that ends the
 * walk. A class without the method is php's `is not implemented!`. */
set_error_handler(function ($n, $s) { echo "  ERR[$n] $s\n"; return true; });
class D { public $context; public static $list; public $i = 0;
  function dir_opendir($p, $o) { return true; }
  function dir_readdir() { return $this->i < count(self::$list) ? self::$list[$this->i++] : false; }
  function dir_rewinddir() { $this->i = 0; return true; } }
class NoRead { public $context; function dir_opendir($p, $o) { return true; } }
stream_wrapper_register('dd', 'D');
stream_wrapper_register('nr', 'NoRead');
foreach ([['a', 'b'], ['a', true, 'b'], ['a', 0, 'b'], ['a', null, 'b'], ['a', 1.5, 'b'], ['a', '', 'b'], [[1]], ['x', new ArrayObject([])]] as $l) {
  D::$list = $l;
  echo json_encode(array_map(fn($v) => is_object($v) ? 'object' : $v, $l)), ": ";
  try { echo json_encode(scandir('dd://x')), "\n"; } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
}
D::$list = ['p', '', 'q'];
echo "readdir: "; $h = opendir('dd://x'); while (($e = readdir($h)) !== false) echo json_encode($e), " "; echo "\n";
echo "DirectoryIterator: "; foreach (new DirectoryIterator('dd://x') as $f) echo json_encode($f->getFilename()), " "; echo "\n";
echo "no dir_readdir: "; $h = opendir('nr://x'); var_dump(readdir($h));
echo "done\n";
--EXPECT--
["a","b"]: ["a","b"]
["a",true,"b"]: ["a"]
["a",0,"b"]: ["0","a","b"]
["a",null,"b"]: ["","a","b"]
["a",1.5,"b"]: ["1.5","a","b"]
["a","","b"]: ["","a","b"]
[[1]]:   ERR[2] Array to string conversion
["Array"]
["x","object"]: Error: Object of class ArrayObject could not be converted to string
readdir: "p" "" "q" 
DirectoryIterator: "p" 
no dir_readdir:   ERR[2] readdir(): NoRead::dir_readdir is not implemented!
bool(false)
done
