"""Bake the launcher's vector ridgelines at build time (Q12.4, one record per x)."""
from math import sin
from struct import pack

# Percentages in the preview's right-hand landscape, back to front.
profiles = [
 [(0,40),(15,47),(30,34),(40,49),(47,45),(56,52),(65,42),(68,46),(75,37),(86,54),(95,35),(100,41)],
 [(0,63),(26,57),(36,45),(41,50),(48,39),(52,43),(64,57),(69,55),(80,34),(85,40),(91,30),(100,42)],
 [(0,48),(35,64),(42,52),(56,68),(60,65),(63,66),(74,54),(78,56),(90,44),(96,49),(100,40)],
 [(0,50),(30,46),(48,63),(62,72),(74,68),(88,55),(100,52)],
]
snow = [(69,55),(80,34),(77,43),(79,40),(76,48),(78,47),(74,52),(75,49)]

def crossings(path,x):
    return sorted(a+(b-a)*(x-u)/(v-u) for (u,a),(v,b) in zip(path,path[1:]) if min(u,v)<=x<max(u,v))

def ridges():
    trees=[]
    for i in range(90):
        x=i*1.14
        y=73+9*sin(x*.063-2.2)+2*sin(x*.14)
        h=1+sin(i*37.1)**4*(4+max(0,x-77)*.51)
        trees.extend([(x,y),(x+.57,y-h)])
    for px in range(1920):
        x=max(0.,((px+.5)/1920-.31)*100/.69)
        heights=[crossings(path,x)[0] for path in profiles+[trees]]
        # Upper edge follows the second peak. The jagged edge can cross
        # a column five times, leaving bands of exposed rock.
        edges=crossings(snow+[snow[0]],x)
        assert len(edges) in (0,2,4,6)
        lower=(edges[1:]+[0.]*5)[:5]
        yield pack('<10H',*(round(y*.0079*1080*16) for y in heights+lower))
