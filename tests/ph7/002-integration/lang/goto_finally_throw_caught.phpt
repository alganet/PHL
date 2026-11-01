--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A finally a goto crosses that throws is caught by an enclosing try in place
--FILE--
<?php
function returns() {
    try {
        try {
            goto label;
        } finally {
            throw new Exception("from the finally");
        }
    } catch (Exception $e) {
        return "the catch returns";
    }
label:
    return "label";
}
var_dump(returns());
function carriesOn() {
    try {
        try {
            goto label;
        } finally {
            throw new Exception("from the finally");
        }
    } catch (Exception $e) {
        echo "caught: ", $e->getMessage(), "\n";
    }
    echo "after the try\n";
label:
    return "end";
}
var_dump(carriesOn());
--EXPECT--
string(17) "the catch returns"
caught: from the finally
after the try
string(3) "end"
