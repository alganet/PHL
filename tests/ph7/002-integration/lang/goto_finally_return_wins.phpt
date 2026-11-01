--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A return in a finally a goto crosses ends the body instead of the jump
--FILE--
<?php
function f() {
    try {
        goto out;
    } finally {
        echo "finally ";
        return 1;
    }
    out:
    echo "unreached ";
    return 2;
}
var_dump(f());
function g() {
    try {
        goto out;
    } finally {
        echo "plain finally ";
    }
    out:
    return 3;
}
var_dump(g());
echo "top: ";
start: try {
    goto start;
} finally {
    echo "finally ends the script\n";
    return;
}
echo "unreached\n";
--EXPECT--
finally int(1)
plain finally int(3)
top: finally ends the script
