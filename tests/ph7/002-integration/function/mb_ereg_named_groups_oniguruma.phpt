--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbregex named groups follow Oniguruma: only they capture, a name may repeat, and they list in its name-table order
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
function show($a) { echo json_encode($a), "\n"; }
var_dump(mb_ereg('(?<a>x)\1', 'xx', $m)); show($m);
var_dump(mb_ereg('(a)\1(?<n>b)', 'aab', $m)); show($m);
var_dump(mb_ereg('(a)(?<n>b)(c)', 'abc', $m)); show($m);
var_dump(mb_ereg('(?<n>a)|(?<n>b)', 'b', $m)); show($m);
var_dump(mb_ereg('(?<n>a)?(?<n>b)?', 'q', $m)); show($m);
var_dump(mb_ereg('(?<n>a)(?<n>b)', 'ab', $m)); show($m);
var_dump(mb_ereg('(?<p>a)(?<q>b)(?<p>c)', 'abc', $m)); show($m);
var_dump(mb_ereg('(?<n>a)\k<n>', 'aa', $m)); show($m);
var_dump(mb_ereg('(?<b>x)(?<a>y)(?<c>z)(?<aa>w)(?<zz>v)(?<m>u)', 'xyzwvu', $m)); show($m);
$p = ''; $s = '';
for ($i = 0; $i < 70; $i++) { $p .= "(?<n$i>.)"; $s .= chr(65 + $i % 26); }
var_dump(mb_ereg($p, $s, $m)); echo implode(',', array_filter(array_keys($m), 'is_string')), "\n";
$p = ''; $s = '';
for ($i = 0; $i < 140; $i++) { $p .= "(?<grp_$i>.)"; $s .= chr(65 + $i % 26); }
var_dump(mb_ereg($p, $s, $m)); echo implode(',', array_filter(array_keys($m), 'is_string')), "\n";
mb_ereg_search_init('abc', '(a)(?<n>b)(c)'); show(mb_ereg_search_regs());
show(mb_split('(?<n>,)(x)', 'a,xb'));
--EXPECTF--

Warning: mb_ereg(): mbregex compile err: numbered backref/call is not allowed. (use name) in %s on line 3
bool(false)
[]

Warning: mb_ereg(): mbregex compile err: numbered backref/call is not allowed. (use name) in %s on line 4
bool(false)
[]
bool(true)
{"0":"abc","1":"b","n":"b"}
bool(true)
{"0":"b","1":false,"2":"b","n":"b"}
bool(true)
{"0":false,"1":false,"2":false,"n":false}
bool(true)
{"0":"ab","1":"a","2":"b","n":"b"}
bool(true)
{"0":"abc","1":"a","2":"b","3":"c","p":"c","q":"b"}
bool(true)
{"0":"aa","1":"a","n":"a"}
bool(true)
{"0":"xyzwvu","1":"x","2":"y","3":"z","4":"w","5":"v","6":"u","a":"y","m":"u","b":"x","c":"z","zz":"v","aa":"w"}
bool(true)
n56,n48,n57,n49,n0,n64,n58,n1,n65,n66,n2,n67,n3,n59,n68,n4,n10,n69,n5,n11,n20,n6,n12,n21,n7,n13,n22,n8,n14,n30,n9,n15,n31,n23,n16,n40,n32,n24,n17,n41,n33,n25,n42,n34,n26,n50,n18,n43,n35,n27,n51,n19,n36,n60,n28,n52,n44,n37,n61,n29,n53,n45,n38,n62,n54,n46,n63,n55,n47,n39
bool(true)
grp_22,grp_74,grp_23,grp_75,grp_24,grp_76,grp_25,grp_77,grp_60,grp_130,grp_26,grp_78,grp_61,grp_131,grp_27,grp_79,grp_62,grp_132,grp_10,grp_63,grp_28,grp_133,grp_11,grp_64,grp_29,grp_134,grp_12,grp_65,grp_135,grp_13,grp_136,grp_14,grp_66,grp_137,grp_120,grp_50,grp_15,grp_67,grp_138,grp_51,grp_16,grp_68,grp_139,grp_121,grp_17,grp_69,grp_52,grp_122,grp_18,grp_53,grp_123,grp_19,grp_54,grp_124,grp_55,grp_125,grp_90,grp_56,grp_126,grp_91,grp_57,grp_127,grp_40,grp_92,grp_58,grp_110,grp_128,grp_41,grp_93,grp_59,grp_111,grp_129,grp_42,grp_94,grp_112,grp_43,grp_95,grp_113,grp_114,grp_96,grp_44,grp_115,grp_97,grp_45,grp_98,grp_0,grp_80,grp_46,grp_116,grp_99,grp_1,grp_81,grp_47,grp_117,grp_30,grp_2,grp_82,grp_48,grp_100,grp_118,grp_31,grp_3,grp_83,grp_49,grp_101,grp_119,grp_32,grp_84,grp_102,grp_33,grp_4,grp_85,grp_103,grp_34,grp_5,grp_86,grp_104,grp_35,grp_6,grp_87,grp_105,grp_70,grp_7,grp_88,grp_106,grp_36,grp_8,grp_89,grp_107,grp_71,grp_37,grp_9,grp_20,grp_108,grp_72,grp_38,grp_21,grp_109,grp_73,grp_39
{"0":"abc","1":"b","n":"b"}
["a","b"]
