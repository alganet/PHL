--TEST--
The zlib wrapper refuses php://output as unseekable and php://memory and php://input as having no descriptor
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--EXTENSIONS--
zlib
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
foreach (["php://output", "PHP://Output", "php://memory", "php://Memory", "php://input"] as $u) {
    foreach (["r", "w", "14"] as $m) {
        var_dump(gzopen($u, $m));
    }
}
$t = gzopen("php://temp", "w");
var_dump(is_resource($t));
gzclose($t);
var_dump(gzopen("php://temp", "14"));
var_dump(fopen("compress.zlib://php://output", "w"));
var_dump(fopen("compress.zlib://php://memory", "r"));
var_dump(file_get_contents("compress.zlib://php://memory"));
var_dump(gzfile("php://memory"));
var_dump(readgzfile("php://output"));
$t = fopen("compress.zlib://php://temp", "w");
var_dump(is_resource($t));
?>
--EXPECTF--

Warning: gzopen(php://output): could not make seekable - php://output in %s on line %d
bool(false)

Warning: gzopen(php://output): could not make seekable - php://output in %s on line %d
bool(false)

Warning: gzopen(php://output): could not make seekable - php://output in %s on line %d
bool(false)

Warning: gzopen(PHP://Output): could not make seekable - PHP://Output in %s on line %d
bool(false)

Warning: gzopen(PHP://Output): could not make seekable - PHP://Output in %s on line %d
bool(false)

Warning: gzopen(PHP://Output): could not make seekable - PHP://Output in %s on line %d
bool(false)

Warning: gzopen(): Cannot represent a stream of type MEMORY as a File Descriptor in %s on line %d
bool(false)

Warning: gzopen(): Cannot represent a stream of type MEMORY as a File Descriptor in %s on line %d
bool(false)

Warning: gzopen(): Cannot represent a stream of type MEMORY as a File Descriptor in %s on line %d
bool(false)

Warning: gzopen(): Cannot represent a stream of type MEMORY as a File Descriptor in %s on line %d
bool(false)

Warning: gzopen(): Cannot represent a stream of type MEMORY as a File Descriptor in %s on line %d
bool(false)

Warning: gzopen(): Cannot represent a stream of type MEMORY as a File Descriptor in %s on line %d
bool(false)

Warning: gzopen(): Cannot represent a stream of type Input as a File Descriptor in %s on line %d
bool(false)

Warning: gzopen(): Cannot represent a stream of type Input as a File Descriptor in %s on line %d
bool(false)

Warning: gzopen(): Cannot represent a stream of type Input as a File Descriptor in %s on line %d
bool(false)
bool(true)

Warning: gzopen(): gzopen failed in %s on line %d
bool(false)

Warning: fopen(compress.zlib://php://output): Failed to open stream: operation failed in %s on line %d
bool(false)

Warning: fopen(): Cannot represent a stream of type MEMORY as a File Descriptor in %s on line %d

Warning: fopen(compress.zlib://php://memory): Failed to open stream: operation failed in %s on line %d
bool(false)

Warning: file_get_contents(): Cannot represent a stream of type MEMORY as a File Descriptor in %s on line %d

Warning: file_get_contents(compress.zlib://php://memory): Failed to open stream: operation failed in %s on line %d
bool(false)

Warning: gzfile(): Cannot represent a stream of type MEMORY as a File Descriptor in %s on line %d
bool(false)

Warning: readgzfile(php://output): could not make seekable - php://output in %s on line %d
bool(false)
bool(true)
