import {base} from './delta.mjs';

// Complete context at both ends, with one edit group per changed region.
const replace=(row,oldCount,newCount,changes,shift=0)=>[
  '@@ -'+row+','+oldCount+' +'+(row+shift)+','+newCount+' @@',
  ' '+base[row-1],...changes,' }'];
const ret='-  return x;', plus='+  return x + 2;', minus='+  return x - 3;';
const local='-  int y = x + 1;', revised='+  int y = x - 4;';
const same=replace(1,3,3,[ret,plus]);
const grow=replace(1,3,4,[ret,revised,minus]);
const shrink=shift=>replace(5,4,3,[local,ret,plus],shift);
const init=replace(5,4,4,[local,revised,'   return x;']);
const both=replace(14,5,5,[local,revised,'   int z = x - 2;',ret,minus]);
export const mixedPatches=diff=>[
  diff(same),diff(grow),diff(shrink(0)),diff(init),diff(both),diff(grow,shrink(1)),
  diff(shrink(0),replace(10,3,3,[ret,minus],-1)),diff(grow,shrink(1),both).replaceAll('\n','\r\n')];
export const mixedInvalid=diff=>[
  diff(replace(1,3,3,[plus,ret])),diff(replace(1,3,3,[ret,'+  return x;'])),
  diff(grow,shrink(0)),diff(grow,shrink(1)).replace('-  int y','-  int z'),
  diff(grow,shrink(1)).replace('alpha','other'),diff(grow)+diff(init),
  diff(['@@ -1,8 +1,8 @@',...same.slice(1),' ',...init.slice(1)]),
  diff(['@@ -1,8 +1,8 @@',...same.slice(1),' ',...base.slice(4,8).map(s=>' '+s)]),
  diff(same).replace('x + 2','call()'),diff(same).replace('x + 2','x * 2'),
  diff(same).replace('x + 2','y + 2'),diff(same).replace('x + 2','x + 20'),
  diff(grow).replace('+1,4','+1,3'),diff(same).replace(' }\n','-}\n+}\n')];
