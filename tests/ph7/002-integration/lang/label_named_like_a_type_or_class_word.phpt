--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A statement label may be any name php does not reserve, self, parent and the scalar type names included
--FILE--
<?php
function f() {
    goto self;
    echo "skipped\n";
    self:
    echo "self\n";
    goto int;
    echo "skipped\n";
    int:
    echo "int\n";
    goto PARENT;
    echo "skipped\n";
    PARENT:
    echo "PARENT\n";
}
f();
foreach (['string: object: bool: float: echo "ok\n";', 'callable: echo 1;'] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
self
int
PARENT
ok
"callable: echo 1;": syntax error, unexpected token "callable", expecting end of file @1
