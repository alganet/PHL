--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
On Windows dirname(), basename() and pathinfo() keep a drive spec the way php does
--SKIPIF--
<?php if (PHP_OS_FAMILY !== 'Windows') die("skip Windows only: drive letters and the backslash separator\n"); ?>
--FILE--
<?php
$paths = ['C:\\', 'C:', 'C:/', 'C:\\a', 'C:a', 'C:\\a\\', 'C:/a/b', '\\\\srv\\share', '\\\\srv\\share\\x', '\\\\srv', '\\', '/', '\\a', 'a\\b\\', 'a\\\\b', 'a/b\\c', 'D:\\x.y.z', 'c:\\.hidden', 'a:b:c', ':', 'C:\\\\', 'C:..', '..\\..\\x', 'x\\.', 'x\\..', ''];
foreach ($paths as $p) {
    $o = [];
    foreach ([1, 2, 3] as $l) { $o[] = dirname($p, $l); }
    echo json_encode($p), ' d=', json_encode($o), ' b=', json_encode(basename($p)), ' b2=', json_encode(basename($p, '.z')), ' p=', json_encode(pathinfo($p)), "\n";
}
--EXPECT--
"C:\\" d=["C:\\","C:\\","C:\\"] b="C" b2="C" p={"dirname":"C:\\","basename":"C","filename":"C"}
"C:" d=["C:","C:","C:"] b="C" b2="C" p={"dirname":"C:","basename":"C","filename":"C"}
"C:\/" d=["C:\\","C:\\","C:\\"] b="C" b2="C" p={"dirname":"C:\\","basename":"C","filename":"C"}
"C:\\a" d=["C:\\","C:\\","C:\\"] b="a" b2="a" p={"dirname":"C:\\","basename":"a","filename":"a"}
"C:a" d=["C:.","C:.","C:."] b="a" b2="a" p={"dirname":"C:.","basename":"a","filename":"a"}
"C:\\a\\" d=["C:\\","C:\\","C:\\"] b="a" b2="a" p={"dirname":"C:\\","basename":"a","filename":"a"}
"C:\/a\/b" d=["C:\/a","C:\\","C:\\"] b="b" b2="b" p={"dirname":"C:\/a","basename":"b","filename":"b"}
"\\\\srv\\share" d=["\\\\srv","\\","\\"] b="share" b2="share" p={"dirname":"\\\\srv","basename":"share","filename":"share"}
"\\\\srv\\share\\x" d=["\\\\srv\\share","\\\\srv","\\"] b="x" b2="x" p={"dirname":"\\\\srv\\share","basename":"x","filename":"x"}
"\\\\srv" d=["\\","\\","\\"] b="srv" b2="srv" p={"dirname":"\\","basename":"srv","filename":"srv"}
"\\" d=["\\","\\","\\"] b="" b2="" p={"dirname":"\\","basename":"","filename":""}
"\/" d=["\\","\\","\\"] b="" b2="" p={"dirname":"\\","basename":"","filename":""}
"\\a" d=["\\","\\","\\"] b="a" b2="a" p={"dirname":"\\","basename":"a","filename":"a"}
"a\\b\\" d=["a",".","."] b="b" b2="b" p={"dirname":"a","basename":"b","filename":"b"}
"a\\\\b" d=["a",".","."] b="b" b2="b" p={"dirname":"a","basename":"b","filename":"b"}
"a\/b\\c" d=["a\/b","a","."] b="c" b2="c" p={"dirname":"a\/b","basename":"c","filename":"c"}
"D:\\x.y.z" d=["D:\\","D:\\","D:\\"] b="x.y.z" b2="x.y" p={"dirname":"D:\\","basename":"x.y.z","extension":"z","filename":"x.y"}
"c:\\.hidden" d=["c:\\","c:\\","c:\\"] b=".hidden" b2=".hidden" p={"dirname":"c:\\","basename":".hidden","extension":"hidden","filename":""}
"a:b:c" d=["a:.","a:.","a:."] b="c" b2="c" p={"dirname":"a:.","basename":"c","filename":"c"}
":" d=[".",".","."] b=":" b2=":" p={"dirname":".","basename":":","filename":":"}
"C:\\\\" d=["C:\\","C:\\","C:\\"] b="C" b2="C" p={"dirname":"C:\\","basename":"C","filename":"C"}
"C:.." d=["C:.","C:.","C:."] b=".." b2=".." p={"dirname":"C:.","basename":"..","extension":"","filename":"."}
"..\\..\\x" d=["..\\..","..","."] b="x" b2="x" p={"dirname":"..\\..","basename":"x","filename":"x"}
"x\\." d=["x",".","."] b="." b2="." p={"dirname":"x","basename":".","extension":"","filename":""}
"x\\.." d=["x",".","."] b=".." b2=".." p={"dirname":"x","basename":"..","extension":"","filename":"."}
"" d=["","",""] b="" b2="" p={"basename":"","filename":""}
