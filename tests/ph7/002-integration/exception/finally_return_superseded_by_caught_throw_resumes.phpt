--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A return from a finally discarded by an outer finally's caught throw resumes after the catch
--FILE--
<?php
function settle() {
    try {
        try {
            try { echo "try\n"; } finally { echo "inner finally\n"; return 42; }
        } finally {
            echo "middle finally\n";
            throw new Exception("3");
        }
    } catch (Exception $e) {
        echo "caught ", $e->getMessage(), "\n";
    }
    echo "after catch\n";
    return "after";
}
function chained() {
    try {
        throw new Exception("1");
    } finally {
        try {
            try {
                try {} finally { return 42; }
            } finally {
                throw new Exception("3");
            }
        } catch (Exception $e) {
            echo "caught inner\n";
        }
        echo "end of finally\n";
    }
}
function looped() {
    foreach ([1, 2] as $i) {
        try {
            try {
                try {} finally { return "loop"; }
            } finally { throw new Exception("t$i"); }
        } catch (Exception $x) { echo "caught ", $x->getMessage(), "\n"; continue; }
    }
    return "after loop";
}
var_dump(settle());
try {
    var_dump(chained());
} catch (Exception $e) {
    echo "outer caught ", $e->getMessage(), "\n";
}
var_dump(looped());
echo "end\n";
--EXPECT--
try
inner finally
middle finally
caught 3
after catch
string(5) "after"
caught inner
end of finally
outer caught 1
caught t1
caught t2
string(10) "after loop"
end
