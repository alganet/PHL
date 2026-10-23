--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_strcut() under UTF-16 cuts whole units, never keeps a high surrogate as the last unit, caps the length from the start as given, and under the plain name lets the mark pick the endianness and never cuts into it
--SKIPIF--
<?php if (!extension_loaded('mbstring')) die('skip mbstring required'); ?>
--FILE--
<?php
$ins = ["\x00A\xD8\x3D\xDE\x00\x00B", "\xD8\x3D\xDE\x00", "\xDE\x00\x00A", "\xD8\x3D\x00A", "\x00A\x00", "\xFE\xFF\x00A\x00B", "\xFF\xFE\x41\x00\x42\x00", "\xFE\xFF", "\x00\xD8\x00\xDE\x41\x00"];
$args = [[0,1],[0,2],[0,3],[0,4],[1,2],[1,3],[2,2],[2,4],[3,2],[4,2],[4,4],[5,1],[6,2],[0,100],[2,null],[-2,null],[-3,2],[0,-1],[1,-2],[7,1],[8,1],[9,1]];
foreach (['UTF-16','UTF-16BE','UTF-16LE'] as $e) foreach ($ins as $in) {
  echo $e, " ", bin2hex($in), ":";
  foreach ($args as [$f,$l]) echo " ", bin2hex(mb_strcut($in,$f,$l,$e));
  echo "\n";
}
--EXPECT--
UTF-16 0041d83dde000042:  0041 0041 0041 0041 0041  d83dde00  de00 de000042  0042 0041d83dde000042 d83dde000042 0042 de00 0041d83dde00 0041   
UTF-16 d83dde00:    d83dde00   de00 de00      d83dde00 de00 de00      
UTF-16 de000041:  de00 de00 de000041 de00 de00 0041 0041      de000041 0041 0041 de00 de00    
UTF-16 d83d0041:    d83d0041   0041 0041      d83d0041 0041 0041      
UTF-16 004100:  0041 0041 0041 0041 0041        0041  0041 0041 0041    
UTF-16 feff00410042:  0041 0041 00410042 0041 0041 0041 00410042 0041 0042 0042   00410042 00410042 0042 0041 00410042 0041   
UTF-16 fffe41004200:  4100 4100 41004200 4100 4100 4100 41004200 4100 4200 4200   41004200 41004200 4200 4100 41004200 4100   
UTF-16 feff:                      
UTF-16 00d800de4100:  00d8 00d8 00d800de 00d8 00d8 00de 00de4100 00de 4100 4100   00d800de4100 00de4100 4100 00de 00d800de 00d8   
UTF-16BE 0041d83dde000042:  0041 0041 0041 0041 0041  d83dde00  de00 de000042  0042 0041d83dde000042 d83dde000042 0042 de00 0041d83dde00 0041   
UTF-16BE d83dde00:    d83dde00   de00 de00      d83dde00 de00 de00      
UTF-16BE de000041:  de00 de00 de000041 de00 de00 0041 0041      de000041 0041 0041 de00 de00    
UTF-16BE d83d0041:    d83d0041   0041 0041      d83d0041 0041 0041      
UTF-16BE 004100:  0041 0041 0041 0041 0041        0041  0041 0041 0041    
UTF-16BE feff00410042:  feff feff feff0041 feff feff 0041 00410042 0041 0042 0042   feff00410042 00410042 0042 0041 feff0041 feff   
UTF-16BE fffe41004200:  fffe fffe fffe4100 fffe fffe 4100 41004200 4100 4200 4200   fffe41004200 41004200 4200 4100 fffe4100 fffe   
UTF-16BE feff:  feff feff feff          feff  feff feff     
UTF-16BE 00d800de4100:  00d8 00d8 00d800de 00d8 00d8 00de 00de4100 00de 4100 4100   00d800de4100 00de4100 4100 00de 00d800de 00d8   
UTF-16LE 0041d83dde000042:  0041 0041 0041d83d 0041 0041 d83d d83dde00 d83d de00 de000042  0042 0041d83dde000042 d83dde000042 0042 de00 0041d83dde00 0041d83d   
UTF-16LE d83dde00:  d83d d83d d83dde00 d83d d83d de00 de00      d83dde00 de00 de00 d83d d83d    
UTF-16LE de000041:  de00 de00 de000041 de00 de00 0041 0041      de000041 0041 0041 de00 de00    
UTF-16LE d83d0041:  d83d d83d d83d0041 d83d d83d 0041 0041      d83d0041 0041 0041 d83d d83d    
UTF-16LE 004100:  0041 0041 0041 0041 0041        0041  0041 0041 0041    
UTF-16LE feff00410042:  feff feff feff0041 feff feff 0041 00410042 0041 0042 0042   feff00410042 00410042 0042 0041 feff0041 feff   
UTF-16LE fffe41004200:  fffe fffe fffe4100 fffe fffe 4100 41004200 4100 4200 4200   fffe41004200 41004200 4200 4100 fffe4100 fffe   
UTF-16LE feff:  feff feff feff          feff  feff feff     
UTF-16LE 00d800de4100:    00d800de   00de 00de4100 00de 4100 4100   00d800de4100 00de4100 4100 00de 00d800de    
