// Synthetic complete functions. All coordinates below refer to the old file,
// except the second range in each header which includes prior deltas.
const open=name=>'int '+name+'(int x) {';
const body='  return x;';
const step='  int y = x + 1;', more='  int z = x - 2;';
const fn=(name,...steps)=>[open(name),...steps,body,'}'];
export const base=[...fn('zebra'),'',...fn('alpha',step),'',...fn('bravo'),'',...fn('cider',step,more)];
const ctx=rows=>rows.map(s=>' '+s);
const add=['@@ -1,3 +1,4 @@',' '+open('zebra'),'+'+step,...ctx([body,'}'])];
const del=['@@ -5,4 +5,3 @@',' '+open('alpha'),'-'+step,...ctx([body,'}'])];
const shift=(h,offset)=>[h[0].replace(/\+(\d+)/,(_,n)=>'+'+(Number(n)+offset)),...h.slice(1)];
const twice=['@@ -14,5 +14,3 @@',' '+open('cider'),'-'+step,'-'+more,...ctx([body,'}'])];
const extend=['@@ -10,3 +10,5 @@',' '+open('bravo'),'+'+step,'+'+more,...ctx([body,'}'])];
const adjacent=['@@ -1,8 +1,9 @@',...add.slice(1),...ctx(base.slice(3,8))];
export const patches=diff=>[diff(add),diff(del),diff(add,shift(del,1)),diff(del,shift(extend,-1)),
  diff(twice),diff(extend),diff(adjacent),diff(add,shift(del,1),extend,shift(twice,2)).replaceAll('\n','\r\n')];
export const invalid=diff=>[diff(add,del),diff(del,add),diff(add,add),diff(add).replace('return x','return 7'),
  diff(add).replace('+1,4','+1,3'),diff(del).replace('-5,4','-5,3'),diff(add).replace('zebra','alpha'),
  diff(['@@ -2,2 +2,3 @@',...add.slice(2)]),diff(['@@ -1,2 +1,3 @@',...add.slice(1,-1)])];
