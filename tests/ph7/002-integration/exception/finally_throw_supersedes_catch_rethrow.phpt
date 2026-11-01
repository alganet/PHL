--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A finally's throw supersedes the exception its catch re-threw
--FILE--
<?php
function run(string $label, Closure $body) {
    try {
        $body();
        echo $label, ": no exception\n";
    } catch (Exception $e) {
        echo $label, ': caught ', $e->getMessage(), ' previous ', $e->getPrevious()?->getMessage() ?? 'none', "\n";
    }
    echo $label, ": carried on\n";
}

run('new exception', function () {
    try {
        throw new Exception('first');
    } catch (Exception $e) {
        throw $e;
    } finally {
        throw new Exception('second');
    }
});

run('same exception', function () {
    try {
        throw new Exception('only');
    } catch (Exception $e) {
        throw $e;
    } finally {
        throw $e;
    }
});

// the outer handler sits in the same function as the finally
try {
    try {
        throw new Exception('first');
    } catch (Exception $e) {
        throw $e;
    } finally {
        throw new Exception('second');
    }
} catch (Exception $e) {
    echo 'inline: caught ', $e->getMessage(), "\n";
}
echo "done\n";
?>
--EXPECT--
new exception: caught second previous first
new exception: carried on
same exception: caught only previous none
same exception: carried on
inline: caught second
done
