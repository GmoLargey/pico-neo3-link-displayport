import json,struct,sys
def load(p):
    d=open(p,'rb').read(); n=struct.unpack_from('<I',d,12)[0]; return json.loads(d[20:20+n]), d[20+n+8:]
def acc(j,b,i):
    a=j['accessors'][i]; v=j['bufferViews'][a['bufferView']]; o=v.get('byteOffset',0)+a.get('byteOffset',0); k={'SCALAR':1,'VEC3':3,'VEC4':4,'MAT4':16}[a['type']]
    st=v.get('byteStride',4*k); return [struct.unpack_from('<%df'%k,b,o+st*x) for x in range(a['count'])]
if __name__=='__main__':
    j,b=load(sys.argv[1]); 
    for i,n in enumerate(j['nodes']): print(i,n.get('name'),n.get('children'),[round(x,4) for x in n.get('translation',[])],[round(x,4) for x in n.get('rotation',[])],n.get('scale'))
    for a in j.get('animations',[]): print(a.get('name'),len(a['channels']),[ (acc(j,b,s['input'])[0],acc(j,b,s['input'])[-1],j['accessors'][s['input']]['count']) for s in a['samplers'][:3]])
