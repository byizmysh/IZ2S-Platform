// Run10 visual identity: analytic mouse, stationary crumbs and original controls.
float polygon(vec2 p,vec2 v[24],int n){
 float d=dot(p-v[0],p-v[0]),s=1.0;
 for(int i=0,j=n-1;i<n;j=i,i++){
  vec2 e=v[j]-v[i],w=p-v[i];vec2 b=w-e*clamp(dot(w,e)/dot(e,e),0.0,1.0);d=min(d,dot(b,b));
  bvec3 test=bvec3(p.y>=v[i].y,p.y<v[j].y,e.x*w.y>e.y*w.x);
  if(all(test)||all(not(test)))s=-s;
 }
 return s*sqrt(d);
}
// Outline sampled from the site's iz-mouse SVG. No texture or sprite frames.
float mouse(vec2 q,float t){
 vec2 v[24]=vec2[24](vec2(69,103),vec2(72,91),vec2(78,80),vec2(86,71),vec2(99,63),vec2(113,60),
  vec2(124,56),vec2(135,56),vec2(146,59),vec2(155,63),vec2(162,68),vec2(181,84),
  vec2(173,92),vec2(163,98),vec2(152,104),vec2(139,108),vec2(124,110),vec2(99,110),
  vec2(85,110),vec2(73,110),vec2(70,109),vec2(69,107),vec2(68.8,105),vec2(69,103.2));
 float body=min(polygon(q,v,24),length(q-vec2(119,48))-25.0);
 float m=fill(body);
 m*=1.0-fill(length(q-vec2(156,80))-3.7);
 float ear=1e4;
 vec2 prev=vec2(108,49);
 for(int i=1;i<=6;i++){
  float u=float(i)/6.0;vec2 next=pow(1.0-u,3.0)*vec2(108,49)+3.0*pow(1.0-u,2.0)*u*vec2(108,39)+3.0*(1.0-u)*u*u*vec2(119,35)+u*u*u*vec2(128,41);
  ear=min(ear,stroke(q,prev,next));prev=next;
 }
 m*=1.0-fill(ear-2.25);
 float wiggle=2.8*sin(t*8.72664626);
 float tail=min(stroke(q,vec2(12,91+wiggle),vec2(36,91+wiggle)),stroke(q,vec2(36,91+wiggle),vec2(44,96)));
 tail=min(tail,stroke(q,vec2(44,96),vec2(44,105)));tail=min(tail,stroke(q,vec2(44,105),vec2(51,110)));
 tail=min(tail,stroke(q,vec2(51,110),vec2(76,110)));
 m=max(m,fill(tail-3.0));m=max(m,fill(length(q-vec2(12,91+wiggle))-5.0));
 // The tilted little crown and dark chevron from the reference author card.
 vec2 crown[24];crown[0]=vec2(130,56);crown[1]=vec2(150,63);crown[2]=vec2(171,61);crown[3]=vec2(162,56);crown[4]=vec2(162,35);crown[5]=vec2(154,39);crown[6]=vec2(145,34);crown[7]=vec2(140,51);
 float hat=polygon(q,crown,8);m=m*(1.0-fill(hat))+line(hat,1.1);
 float chevron=min(stroke(q,vec2(145,72),vec2(132,66)),stroke(q,vec2(132,66),vec2(139,88)));
 m*=1.0-fill(chevron-3.1);
 return clamp(m,0.0,1.0);
}

