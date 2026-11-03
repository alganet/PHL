--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unserialize(): an O: payload for a Serializable class without __unserialize() is "Erroneous data format"
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=E_ALL & ~E_DEPRECATED
--FILE--
<?php
/* A class implementing Serializable reads only its own `C:` form, unless it
 * also has __unserialize(). php refuses an `O:` payload for one without it:
 * "Erroneous data format for unserializing 'C'", blamed just past the '{'.
 * This engine built the object and ran its __wakeup(). */
class UsfOld implements Serializable {
    public function serialize() { return 'x'; }
    public function unserialize($data) { echo "  unserialize($data)\n"; }
    public function __wakeup() { echo "  __wakeup\n"; }
}
class UsfBoth implements Serializable {
    public function serialize() { return 'x'; }
    public function unserialize($data) {}
    public function __serialize(): array { return []; }
    public function __unserialize(array $data): void { echo "  __unserialize\n"; }
}
foreach (['O:6:"UsfOld":0:{}', 'a:1:{i:0;O:6:"UsfOld":1:{s:1:"a";i:1;}}', 'O:7:"UsfBoth":0:{}', 'C:6:"UsfOld":1:{x}'] as $usfPayload) {
    echo json_encode($usfPayload), "\n";
    var_dump(unserialize($usfPayload));
}
?>
--EXPECTF--
"O:6:\"UsfOld\":0:{}"

Warning: Erroneous data format for unserializing 'UsfOld' in %s on line 19

Warning: unserialize(): Error at offset 16 of 17 bytes in %s on line 19
bool(false)
"a:1:{i:0;O:6:\"UsfOld\":1:{s:1:\"a\";i:1;}}"

Warning: Erroneous data format for unserializing 'UsfOld' in %s on line 19

Warning: unserialize(): Error at offset 25 of 39 bytes in %s on line 19
bool(false)
"O:7:\"UsfBoth\":0:{}"
  __unserialize
object(UsfBoth)#1 (0) {
}
"C:6:\"UsfOld\":1:{x}"
  unserialize(x)
object(UsfOld)#1 (0) {
}
