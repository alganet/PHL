--CREDITS--
SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
phl interpreter CLI help
--SKIPIF--
<?php
// Engine identity: this can never be cross-engine.
if (function_exists('zend_version')) { echo 'skip PHL-only by construction: asserts the --help text (engine identity)'; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$fp = popen("\"$phl\" --help", "r");
$out = '';
while (!feof($fp)) {
    $out .= fgets($fp);
}
fclose($fp);
echo $out;
?>
--EXPECT--
phl [-h|--help|-b|-i|-l|-s|-w|-v|--version|-r code|-B code|-R code|-F file|-E code|--rf name|--rc name|--re name|--ini|--ini=diff|-d name=value|-c inifile|-n] path/to/php_file [script args]
phl -S host:port [-t docroot] [router.php]
	-B code / -E code: Run code before / after the lines of standard input
	-b: Dump PH7 byte-code instructions
	-i: Display interpreter information and exit
	-l: Syntax-check (lint) the given file and exit
	-n: Use no php.ini file (phl reads one only when -c names it)
	--ini: Show configuration file names; --ini=diff: INI entries that differ from the built-in default
	-R code / -F file: Run code / the file for each line of standard input ($argn, $argi)
	-r code: Run code from command line (no tags needed)
	-s: Output the given file (or standard input) highlighted as HTML
	-w: Output the given file (or standard input) stripped of comments and whitespace
	-S host:port: Start the built-in development server
	-t docroot: Document root for the server (default: current directory)
	-v, --version: Display version information and exit
	-h, --help: Display this message and exit
--CLEAN--
<?php
unset($phl, $fp, $out);
