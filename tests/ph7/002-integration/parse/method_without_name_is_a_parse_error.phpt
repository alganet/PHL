--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A method whose name is no identifier is php syntax error at that token
--FILE--
<?php
echo "never\n";
class C {
    public function 5() {}
}
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected integer "5" in %s on line 4%A
