import QtQuick
import Style 1.0

Canvas {
    id: view
    property bool online: false
    readonly property var ink: AmneziaStyle.color
    onOnlineChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()

    onPaint: {
        const c = getContext("2d")
        c.reset()
        if (!width || !height)
            return
        const base = ink.bgBase
        const far = online ? ink.ridgeFarActive : ink.ridgeFar
        const middle = online ? ink.ridgeMiddleActive : ink.ridgeMiddle
        const near = online ? ink.ridgeNearActive : ink.ridgeNear
        const dusk = online ? ink.dawn : ink.twilight
        const pine = online ? ink.pineActive : ink.pine
        const light = online ? ink.horizonActive : ink.horizon
        let seed = 786
        function noise() {
            seed = (seed * 16807) % 2147483647
            return seed / 2147483647
        }
        function shape(points, fill) {
            c.beginPath()
            c.moveTo(points[0], points[1])
            for (let i=2; i<points.length; i+=2)
                c.lineTo(points[i],points[i+1])
            c.closePath()
            c.fillStyle=fill
            c.fill()
        }
        function disc(x,y,r,color) {
            c.beginPath()
            c.arc(x,y,r,0,Math.PI*2)
            c.fillStyle=color
            c.fill()
        }
        function fade(x,y,xx,yy,colors) {
            let g=c.createLinearGradient(x,y,xx,yy)
            for(let i=0;i<colors.length;i+=2)
                g.addColorStop(colors[i],colors[i+1])
            return g
        }
        function tree(x,y,h,color) {
            const w=h*(0.11+noise()*0.06)
            c.fillStyle=color
            c.fillRect(x-w*0.06,y-h,w*0.12,h)
            for(let i=1;i<=5;i++) {
                let b=y-h*(0.9-i*0.16)
                let span=w*(i+1)/6
                shape([x,b-h*0.31,x-span,b+noise()*2,x,b-h*0.04,x+span,b+noise()*2],color)
            }
        }
        function ridge(points,color,trees) {
            let line=[]
            for(let i=2;i<points.length;i+=2){
                const x0=points[i-2], x1=points[i], y0=points[i-1], y1=points[i+1]
                for(let x=x0;x<x1;x+=2) {
                    const y=y0+(y1-y0)*(x-x0)/(x1-x0)+noise()*2+Math.sin(x*0.33)*0.8
                    line.push(x,y)
                    if(trees && noise()>0.23) tree(x,y+3,4+noise()*trees,color)
                }
            }
            line.push(684,205,0,205)
            shape(line,color)
        }

        c.save()
        c.scale(width/680,height/280)
        c.fillStyle=fade(0,0,0,202,[0,online?ink.skyActive:ink.skyNight,0.59,dusk,0.98,light])
        c.fillRect(0,0,680,204)
        for(let i=0;i<155;i++) {
            const x=noise()*680,y=noise()*130
            disc(x,y,noise()*0.86+0.14,Qt.alpha(ink.moon,0.25+noise()*0.65))
        }
        const mx=width < 490 ? 525 : 493, my=89
        let halo=c.createRadialGradient(mx,my,2,mx,my,126)
        halo.addColorStop(0,Qt.alpha(light,0.55))
        halo.addColorStop(1,Qt.alpha(light,0))
        c.fillStyle=halo
        c.fillRect(0,0,680,204)
        c.save()
        c.translate(mx,my)
        c.scale(Math.min(1,height/280*680/width),Math.min(1,width/680*280/height))
        disc(0,0,30,ink.moon)
        c.restore()
        for(let i=0;i<24;i++) {
            const x=235+noise()*460,y=90+noise()*61
            const w=10+noise()*110
            shape([x-w,y,x-0.42*w,y-1,x-0.28*w,y-2.7,x,y-2,x+0.6*w,y],Qt.alpha(light,0.11+noise()*0.16))
        }
        ridge([0,105,279,122,337,94,388,134,412,120,446,150,465,143,494,161,551,112,565,118,600,92,684,130],far,0)
        ridge([0,112,311,96,329,113,347,118,378,145,410,154,466,177,492,174,546,149,561,154,626,103,684,129],middle,0)
        ridge([0,126,262,97,320,134,360,144,405,168,454,181,483,193,545,173,610,146,684,90],near,7)
        ridge([0,122,293,142,326,163,369,167,409,190,430,200,504,205,555,192,624,171,684,132],pine,19)
        c.fillStyle=fade(0,202,0,280,[0,light,0.18,dusk,0.62,near,1,pine])
        c.fillRect(0,202,680,78)
        for(let i=0;i<370;i++){
            const t=noise(),x=296+noise()*400,y=202+78*t
            c.fillStyle=Qt.alpha(noise()>0.5?pine:light,0.08+noise()*0.26)
            c.fillRect(x,y,2+noise()*35,0.3+noise()*0.85)
        }
        for(let i=0;i<94;i++){
            let t=noise(), x=mx+(noise()-0.5)*(12+t*78)
            c.fillStyle=Qt.alpha(ink.moon,(1-t)*(0.12+noise()*0.8))
            c.fillRect(x-6,202+t*62,2+noise()*18,0.4+noise()*0.96)
        }
        shape([0,176,327,191,392,199,452,216,373,221,343,234,436,257,525,280,0,280],pine)
        shape([680,119,650,177,602,198,532,220,601,222,621,226,568,241,467,280,680,280],pine)
        for(let i=0;i<36;i++){
            const x=590+noise()*98
            tree(x,216-(x-590)*0.28,12+(x-580)*noise()*0.77,pine)
        }
        shape([539,217,574,206,630,204,675,222],pine)
        c.fillStyle=base
        c.fillRect(560,191,34,19)
        shape([554,193,569,178,590,178,600,193],base)
        shape([559,193,569,182,579,193],near)
        c.fillRect(585,174,4,8)
        c.fillStyle=online?ink.moon:ink.horizon
        for(let x of [565,579,587]) {
            c.fillRect(x,195,4,6)
            c.fillRect(x+5,195,1,6)
        }
        for(let i=0;i<17;i++){
            c.fillStyle=Qt.alpha(ink.horizon,noise()*0.65)
            c.fillRect(571+noise()*17,222+noise()*12,noise()*9,1)
        }
        for(let i=0;i<27;i++) {
            const x=233+noise()*164
            tree(x,245+(x-320)*0.3,25+noise()*64,pine)
        }
        for(let x of [625,641,654,677])
            tree(x,270,82+(x-620)*1.8,base)
        shape([0,222,314,213,370,240,404,243,417,255,434,252,455,265,513,270,526,281,0,281],base)
        shape([465,281,520,260,538,259,566,242,594,243,625,224,668,226,680,207,680,281],base)
        for(let i=0;i<30;i++) {
            const x=572+noise()*100
            tree(x,258-(x-572)*0.28,5+noise()*21,base)
        }
        for(let x of [342,361,388,407])
            tree(x,249,42+noise()*48,base)
        c.fillStyle=fade(0,0,680,0,[0,base,0.19,base,0.34,Qt.alpha(base,0.94),0.50,Qt.alpha(base,0.55),0.69,Qt.alpha(base,0)])
        c.fillRect(0,0,680,280)
        if(width < 510) {
            c.fillStyle=fade(0,0,525,0,[0,base,0.44,Qt.alpha(base,0.9),1,Qt.alpha(base,0)])
            c.fillRect(0,0,680,280)
        }
        c.fillStyle=fade(0,222,0,280,[0,Qt.alpha(base,0),1,base])
        c.fillRect(0,222,680,58)
        c.restore()
    }
}
