--TEST--
A read filter's refusal fails the fill that met it, as php's readers each see it
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
class nth extends php_user_filter {
    public static $fail = 2;
    private $n = 0;
    function filter($in, $out, &$consumed, $closing): int {
        while ($b = stream_bucket_make_writeable($in)) {
            $consumed += $b->datalen;
            if (++$this->n == self::$fail) return PSFS_ERR_FATAL;
            stream_bucket_append($out, $b);
        }
        return PSFS_PASS_ON;
    }
}
stream_filter_register('nth', 'nth');
function mk($fail, $chunk = 4) {
    nth::$fail = $fail;
    $s = fopen('php://memory', 'wb+');
    fwrite($s, "ab\ncd\nef\ngh\nij\nkl\n");
    rewind($s);
    stream_set_chunk_size($s, $chunk);
    stream_filter_append($s, 'nth', STREAM_FILTER_READ);
    return $s;
}
foreach ([1, 2, 3, 6] as $fail) {
    echo "== fail at $fail\n";
    $s = mk($fail); $r = []; for ($i = 0; $i < 7; $i++) $r[] = json_encode(fgets($s)); echo "fgets ", implode(' ', $r), " eof=", json_encode(feof($s)), "\n";
    $s = mk($fail); $r = []; for ($i = 0; $i < 7; $i++) $r[] = json_encode(fread($s, 5)); echo "fread5 ", implode(' ', $r), "\n";
    $s = mk($fail); $r = []; for ($i = 0; $i < 4; $i++) $r[] = json_encode(fread($s, 100)); echo "fread100 ", implode(' ', $r), "\n";
    $s = mk($fail); $r = []; for ($i = 0; $i < 7; $i++) $r[] = json_encode(stream_get_line($s, 100, "\n")); echo "sgl ", implode(' ', $r), "\n";
    $s = mk($fail); $r = []; for ($i = 0; $i < 3; $i++) $r[] = json_encode(stream_get_contents($s)); echo "sgc ", implode(' ', $r), "\n";
    $s = mk($fail); $r = []; for ($i = 0; $i < 7; $i++) $r[] = json_encode(fgetc($s)); echo "fgetc ", implode(' ', $r), "\n";
    $s = mk($fail, 8192); $r = []; for ($i = 0; $i < 3; $i++) $r[] = json_encode(fgets($s)); echo "fgets-big ", implode(' ', $r), "\n";
    $s = mk($fail); echo "file ", json_encode(fpassthru($s)), "\n";
}
--EXPECT--
== fail at 1
fgets false false false false false false false eof=true
fread5 false "" "" "" "" "" ""
fread100 false "" "" ""
sgl false false false false false false false
sgc "" "" ""
fgetc false false false false false false false
fgets-big false false false
file -1
== fail at 2
fgets "ab\n" false false false false false false eof=true
fread5 "ab\nc" "" "" "" "" "" ""
fread100 "ab\nc" "" "" ""
sgl "ab" false "c" false false false false
sgc "ab\nc" "" ""
fgetc "a" "b" "\n" "c" false false false
fgets-big "ab\n" "cd\n" "ef\n"
file ab
c4
== fail at 3
fgets "ab\n" "cd\n" false false false false false eof=true
fread5 "ab\ncd" "\nef" "" "" "" "" ""
fread100 "ab\ncd\nef" "" "" ""
sgl "ab" "cd" false "ef" false false false
sgc "ab\ncd\nef" "" ""
fgetc "a" "b" "\n" "c" "d" "\n" "e"
fgets-big "ab\n" "cd\n" "ef\n"
file ab
cd
ef8
== fail at 6
fgets "ab\n" "cd\n" "ef\n" "gh\n" "ij\n" "kl\n" false eof=true
fread5 "ab\ncd" "\nef\ng" "h\nij\n" "kl\n" "" "" ""
fread100 "ab\ncd\nef\ngh\nij\nkl\n" "" "" ""
sgl "ab" "cd" "ef" "gh" "ij" "kl" false
sgc "ab\ncd\nef\ngh\nij\nkl\n" "" ""
fgetc "a" "b" "\n" "c" "d" "\n" "e"
fgets-big "ab\n" "cd\n" "ef\n"
file ab
cd
ef
gh
ij
kl
18
