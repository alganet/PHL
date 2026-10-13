--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: Phar::webPhar() and Phar::mungServer() outside a web request
--DESCRIPTION--
webPhar() first opens the archive the running file is, as mapPhar() does: a
file that never declared `__halt_compiler();` is "must be declared in a phar",
one that did but is no archive is the reader's refusal, and an archive opens
and takes the alias given. With no web request to answer it then returns. A
rewrite callback that cannot be called is refused before any of that.
mungServer() checks its list: not empty, at most four, strings only.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharweb-' . getmypid();
@mkdir($d);
function m($s) {
    global $d;
    return strtr(str_replace([$d, strtr($d, '\\', '/')], 'D', $s), '\\', '/');
}
function t($label, $fn) {
    try {
        $r = var_export($fn(), true);
        echo "$label: $r\n";
    } catch (Throwable $e) {
        echo "$label: ", get_class($e), ': ', m($e->getMessage()), "\n";
    }
}
t('mungServer([])', fn() => Phar::mungServer([]));
t('mungServer([PHP_SELF])', fn() => Phar::mungServer(['PHP_SELF']));
t('mungServer(five)', fn() => Phar::mungServer(['PHP_SELF', 'REQUEST_URI', 'SCRIPT_NAME', 'SCRIPT_FILENAME', 'PHP_SELF']));
t('mungServer([1])', fn() => Phar::mungServer([1]));
t('mungServer([unknown])', fn() => Phar::mungServer(['bogus']));
t('webPhar() in a plain file', fn() => Phar::webPhar());
t('webPhar() with a bad rewrite', fn() => Phar::webPhar(null, null, null, [], 'phlt_no_such_function'));

file_put_contents("$d/halt.php", "<?php\nt('webPhar() in a halted file', fn() => Phar::webPhar());\n__halt_compiler(); not an archive");
include "$d/halt.php";

$p = new Phar("$d/web.phar");
$p['index.php'] = '<?php echo "index\n";';
$p->setStub('<?php t("webPhar() in an archive", fn() => Phar::webPhar("phlt-web-alias")); include "phar://phlt-web-alias/index.php"; __HALT_COMPILER();');
unset($p);
include "$d/web.phar";

unlink("$d/halt.php");
unlink("$d/web.phar");
rmdir($d);
?>
--EXPECT--
mungServer([]): PharException: No values passed to Phar::mungServer(), expecting an array of any of these strings: PHP_SELF, REQUEST_URI, SCRIPT_FILENAME, SCRIPT_NAME
mungServer([PHP_SELF]): NULL
mungServer(five): PharException: Too many values passed to Phar::mungServer(), expecting an array of any of these strings: PHP_SELF, REQUEST_URI, SCRIPT_FILENAME, SCRIPT_NAME
mungServer([1]): PharException: Non-string value passed to Phar::mungServer(), expecting an array of any of these strings: PHP_SELF, REQUEST_URI, SCRIPT_FILENAME, SCRIPT_NAME
mungServer([unknown]): NULL
webPhar() in a plain file: PharException: __HALT_COMPILER(); must be declared in a phar
webPhar() with a bad rewrite: TypeError: Phar::webPhar(): Argument #5 ($rewrite) must be a valid callback or null, function "phlt_no_such_function" not found or invalid function name
webPhar() in a halted file: PharException: manifest cannot be larger than 100 MB in phar "D/halt.php"
webPhar() in an archive: NULL
index
