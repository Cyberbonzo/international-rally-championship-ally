#version 120
uniform sampler2D scene;
uniform vec4 camera;
const vec2 stepUV=vec2(1./1920.,1./1080.);
const vec3 L=vec3(.238,.674,.088);
const vec3 sunlight=vec3(.965,.760,.518);
float hash(vec2 p){
    vec3 a=fract(vec3(p.xyx)*vec3(.1031,.1030,.0973));
    a+=dot(a,a.yzx+33.33);
    return fract((a.x+a.y)*a.z);
}
float noise(vec2 p){
    vec2 g=floor(p),f=fract(p);
    f=f*f*(3.-2.*f);
    return mix(mix(hash(g),hash(g+vec2(1,0)),f.x),
               mix(hash(g+vec2(0,1)),hash(g+vec2(1,1)),f.x),f.y);
}
float cumulus(vec2 p){
    mat2 rot=mat2(1.72,1.06,-1.06,1.72);
    float a=.53,v=0.;
    for(int i=0;i<6;i++){v+=a*noise(p);p=rot*p+vec2(7.45,1.27);a*=.502;}
    return v;
}
vec3 skies(vec3 original,vec3 ray,float rim){
    float h=clamp(ray.y,0.,1.);
    float bright=smoothstep(.06,.38,dot(original,L));
    float blue=smoothstep(.04,.32,original.b-original.r);
    float air=smoothstep(0.,.61,h);
    vec3 zenith=mix(vec3(.285,.440,.575),vec3(.069,.384,.665),blue);
    vec3 light=mix(vec3(.855,.871,.868),vec3(.936,.883,.764),blue);
    vec3 c=mix(light,zenith,sqrt(air));
    vec2 p=ray.xz/(max(h,.005)+.074)*.90;
    float q=cumulus(p+vec2(2.5,6.9));
    float thick=smoothstep(.32+blue*.145,.74,q);
    float lining=smoothstep(.35,.7,q)-smoothstep(.55,.78,q);
    vec3 cloud=mix(vec3(.985,.981,.959),vec3(.492,.585,.689),smoothstep(.49,.87,q));
    cloud+=sunlight*lining*rim*.23;
    c=mix(c,cloud,thick*smoothstep(.0,.135,h));
    c+=sunlight*rim*(.095+blue*.22)*(1.-.6*thick);
    // Keep the original horizon relief, cloud silhouettes, weather and night colours.
    vec3 lit=mix(original,c,.66+.23*blue);
    return mix(original,lit,bright);
}
float depth(float x){return mod(max(0.,floor(x*255.+.5)-3.),80.)/79.;}
float occ(vec4 s,float z){
    if(s.a<.012)return 0.;
    float d=depth(s.a)-z;
    return smoothstep(.017,.095,d)*(1.-smoothstep(.24,.62,d));
}
uniform vec4 instruments;
const vec3 aqua=vec3(.08,.92,.87);
const vec3 ink=vec3(.027,.054,.090);
const vec3 vermilion=vec3(1.,.194,.105);
float stripe(float x,float center,float width){
    return 1.-smoothstep(width-.76,width+.76,abs(x-center));
}
vec3 dial(vec2 p){
    float r=length(p);
    float angle=atan(p.y,p.x);
    float u=mod(angle-2.0943951+6.2831853,6.2831853);
    float val=mod(instruments.x-2.0943951+6.2831853,6.2831853);
    if(val>5.38)val=0.;
    vec3 face=ink+vec3(.08,.109,.14)*clamp(.42-p.y/430.+.32*r/190.,0.,1.);
    face+=vec3(.035,.046,.06)*stripe(r,183.,6.);
    face+=vec3(.47,.57,.63)*stripe(r,189.,1.);
    face*=1.-.65*smoothstep(189.,192.,r);
    if(u<4.72){
        vec3 band=u>3.65?vermilion:aqua;
        float active=1.-smoothstep(val-.006,val+.006,u);
        float arc=stripe(r,168.,5.4);
        face=mix(face,band,arc*(max(u>3.65?.75:.18,active)));
        face+=.24*band*exp(-.067*abs(r-168.))*active;
        float t=u*1.9098593;
        float major=1.-smoothstep(.011,.025,abs(fract(t+.5)-.5));
        float minor=1.-smoothstep(.030,.105,abs(fract(t*5.+.5)-.5));
        face=mix(face,vec3(.58,.71,.76),minor*stripe(r,151.,5.));
        face=mix(face,u>3.65?vermilion:vec3(.94,.98,1.),major*stripe(r,143.,13.));
        face+=vec3(.18,.25,.31)*stripe(r,119.,.65);
    }
    vec2 n=vec2(cos(instruments.x),sin(instruments.x));
    float along=dot(n,p),crossd=abs(dot(vec2(-n.y,n.x),p));
    float pointer=(1.-smoothstep(3.,4.6,crossd+along*.012))*step(-27.,along)*(1.-smoothstep(157.,159.,along));
    face=mix(face,along<104.?vec3(1.):vermilion,pointer);
    face=mix(face,ink,1.-smoothstep(21.,23.,r));
    face+=vec3(.65,.78,.85)*stripe(r,20.,1.4);
    face+=aqua*.93*(1.-smoothstep(5.,7.,r));
    return face;
}
vec3 navigation(vec3 base,vec2 pix){
    vec2 edge=min(pix-vec2(1491,675),vec2(1872,1056)-pix);
    float frame=min(edge.x,edge.y);
    float t=dot(base,L);
    float chroma=max(base.r,max(base.g,base.b))-min(base.r,min(base.g,base.b));
    vec3 c=mix(ink*.85,vec3(.16,.236,.305),smoothstep(.04,.36,t));
    c=mix(c,vec3(.91,.987,1.),smoothstep(.36,.72,t));
    if(t>.13 && t<.255)c=ink+vec3(.028,.036,.05);
    if(chroma>.10)c=base;
    if(frame<6.)c=mix(ink,vec3(.50,.62,.68),stripe(frame,2.,1.));
    if(frame<5. && min(edge.x,edge.y)<4. && max(edge.x,edge.y)<26.) c=aqua;
    return c;
}

void main(){
    vec2 uv=vec2(gl_FragCoord.x/1920.,1.-gl_FragCoord.y/1080.);
    vec4 raw=texture2D(scene,uv);
    float tag=floor(raw.a*255.+.5);
    vec2 pixel=vec2(gl_FragCoord.x,1080.-gl_FragCoord.y);
    vec2 delta=pixel-vec2(instruments.w,868.5);
    if(instruments.y>.5 && dot(delta,delta)<192.0*192.0){
        gl_FragColor=vec4(dial(delta),1.);return;
    }
    if(instruments.z>.5 && pixel.x>=1491. && pixel.x<1872. && pixel.y>=675. && pixel.y<1056.){
        gl_FragColor=vec4(navigation(raw.rgb,pixel),1.);return;
    }
    if(tag<.5){
        vec3 ui=raw.rgb;
        if(ui.r>.13 && ui.b>.13 && ui.g<.035 && abs(ui.b-ui.r)<.16) ui=ink+vec3(.018,.061,.092);
        if(pixel.y>23. && pixel.y<121. && (instruments.y>.5 || instruments.z>.5)){

            if(pixel.y>114. && pixel.y<120. && (pixel.x>48. && pixel.x<342. || pixel.x>354. && pixel.x<528. || instruments.w<260. && pixel.x>1380. && pixel.x<1872. || instruments.w>260. && ((pixel.x>588. && pixel.x<1080.) || (pixel.x>1092. && pixel.x<1578.) || (pixel.x>1638. && pixel.x<1872.))) && dot(raw.rgb,L)<.09)ui=aqua*.90;
        }
        gl_FragColor=vec4(ui,1.);return;
    }
    vec2 pos=(uv-vec2(.5))*vec2(1920.,1080.)/864.;
    vec3 ray=normalize(vec3(pos.x,-pos.y*camera.w+camera.z,camera.w+pos.y*camera.z));
    ray.xz=mat2(camera.y,-camera.x,camera.x,camera.y)*ray.xz;
    float sun=max(dot(ray,normalize(vec3(.92,.355,-.345))),0.);
    float rim=pow(sun,8.);
    vec2 x=vec2(stepUV.x,0),y=vec2(0,stepUV.y);
    vec4 a=texture2D(scene,uv-x),b=texture2D(scene,uv+x);
    vec4 c=texture2D(scene,uv-y),d=texture2D(scene,uv+y);
    vec3 col=raw.rgb;
    if(tag==1.){
        vec3 broad=(texture2D(scene,uv-3.*x).rgb+texture2D(scene,uv+3.*x).rgb+
            texture2D(scene,uv-3.*y).rgb+texture2D(scene,uv+3.*y).rgb)*.25;
        col=skies(mix(col,broad,.28),ray,rim);
    } else {
        float z=depth(raw.a);
        bool ground=tag>=83. && tag<163.;
        bool car=tag>=163.;
        float lum=dot(col,L);
        vec3 north=(a.rgb+b.rgb+c.rgb+d.rgb)*.25;
        float diff=abs(dot(a.rgb-b.rgb,L))+abs(dot(c.rgb-d.rgb,L));
        float edge=smoothstep(.19,.58,diff);
        col+=clamp(col-north,vec3(-.047),vec3(.047))*(.68-edge*1.21);
        vec3 lo=min(min(a.rgb,b.rgb),min(c.rgb,d.rgb));
        vec3 hi=max(max(a.rgb,b.rgb),max(c.rgb,d.rgb));
        col=clamp(col,min(lo,raw.rgb),max(hi,raw.rgb));
        if(edge>.08 && min(min(a.a,b.a),min(c.a,d.a))>.001){
            // Soften stair steps across sloping silhouettes, not the road texture.
            vec2 grad=vec2(dot(b.rgb-a.rgb,L),dot(d.rgb-c.rgb,L));
            vec2 dir=vec2(-grad.y,grad.x)/(length(grad)+.001);
            vec2 diag=sign(dir)*stepUV;
            vec3 edgeCol=.5*(texture2D(scene,uv+diag).rgb+texture2D(scene,uv-diag).rgb);
            col=mix(col,clamp(edgeCol,lo,hi),edge*.29*abs(2.*dir.x*dir.y));
        }
        float shadow=occ(texture2D(scene,uv-6.*x),z)+occ(texture2D(scene,uv+6.*x),z)+
                     occ(texture2D(scene,uv-5.*y),z)+occ(texture2D(scene,uv+5.*y),z);
        col*=1.-.073*shadow;
        if(ground && z>.05){
            // Occluders at the verge and immediately below cars.
            float oc=0.;
            for(int i=1;i<=5;i++){
                float h=float(i)*6.*(z+.28);
                oc+=occ(texture2D(scene,uv-y*h+x*h*.40),z);
                oc+=occ(texture2D(scene,uv-y*h-x*h*.40),z);
            }
            col*=1.-.031*oc;
        }
        // Cool open shadows and a warm key. Avoid clipping sunlit snow.
        col*=mix(vec3(.90,.989,1.115), vec3(1.095,1.032,.937),smoothstep(.08,.71,lum));
        float leaf=smoothstep(.015,.155,col.g-max(col.r,col.b));
        col=mix(col,col*vec3(1.16,.922,.925)+vec3(.036,.008,.021),leaf);
        if(ground){
            float neutral=1.-smoothstep(.015,.085,max(col.r,col.g)-min(col.b,col.r));
            float sheen=neutral*(1.-smoothstep(.18,.82,z))*.73;
            col+=vec3(.058,.083,.108)*sheen*(.75+.65*rim);
            col*=1.+.055*rim;
        }
        if(car){
            float glass=smoothstep(.042,.133,raw.b-max(raw.g,raw.r))*(1.-smoothstep(.41,.70,lum));
            float gleam=pow(max(0.,1.-abs(pos.y-.236)*6.),3.);
            vec3 reflected=mix(vec3(.034,.084,.144),vec3(.412,.644,.862),gleam);
            float ridge=noise(ray.xz*23.)*.020+noise(ray.xz*64.)*.007;
            float line=smoothstep(.233+ridge,.242+ridge,pos.y+pos.x*pos.x*.12);
            reflected*=mix(1.,.64,line);
            col=mix(col,reflected+col*.37,.56*glass);
            col+=glass*.053*pow(max(0.,1.-abs(pos.x-.065+pos.y*.3)*6.),2.);
            col+=vec3(1.,.91,.72)*(.023+.087*rim)*smoothstep(.44,.77,lum);
            col+=vec3(.065,.097,.130)*gleam*smoothstep(.13,.5,lum);
            col*=1.03;
            float trim=smoothstep(.36,.91,lum);
            col+=vec3(.10,.084,.070)*trim*pow(max(0.,1.-abs(pos.y-.190)*9.),3.);
            float brake=smoothstep(.22,.55,col.r-max(col.g,col.b));
            col+=vec3(.15,.033,.012)*brake;
        }
        // Local contrast and atmospheric perspective from actual vertex depth.
        float t=dot(col,L);
        col=mix(vec3(t),col,1.04);
        col=(col-.34)*1.117+.358;
        col+=vec3(.013,.026,.046)*max(0.,1.-lum*3.);
        col-=max(col-.74,vec3(0.))*.44;
        col+=max(0.,.25-lum)*vec3(.049,.05,.048);
        if(!ground && !car){
            // The original tree sprites are lit in their diffuse texture.
            // Warm only their exposed tips, leaving dark canopies intact.
            col+=leaf*smoothstep(.18,.65,lum)*vec3(.079,.026,.0);
        }
        float aerial=(1.-smoothstep(.004,.27,z))*(car?.035:.205);
        col=mix(col,vec3(.645,.776,.865)+rim*vec3(.198,.111,.061),aerial*smoothstep(.025,.21,lum));
        col+=rim*sunlight*.034*(1.-z);
    }
    vec2 v=uv*(1.-uv);
    col*=.908+.116*sqrt(16.*v.x*v.y);
    gl_FragColor=vec4(clamp(col,0.,1.),1.);
}

