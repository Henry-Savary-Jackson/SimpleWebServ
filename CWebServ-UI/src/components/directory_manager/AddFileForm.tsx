import { useContext, useState } from "react"
import { FileTreeContext } from "../../providers/FileTreeProvider"
import { Alert, Button, Form, FormCheck, FormControl, FormGroup, FormLabel, Modal, ModalBody, ModalDialog, ModalFooter, ModalHeader } from "react-bootstrap"
import { postDirectory, postFile, type FileData } from "../../utils/RequestUtils"
import { CSRFContext } from "../../providers/CSRFProvider"
import { FileModalContext } from "../../providers/AddFileModalProvider"


export default function addFileForm({ filePath, show}: { filePath: string, show: boolean}) {
    const { addFile } = useContext(FileTreeContext)
    const {hideModal} = useContext(FileModalContext)
    const csrf = useContext(CSRFContext)

    let [file, setFile] = useState(null)
    let [fileName, setFileName] = useState("")
    let [isDir, setIsDir] = useState(false)

    let [error, setError] = useState("")

    return <Modal show={show}><ModalDialog >
        <ModalHeader>
            {error && <Alert variant="danger">{error}</Alert>}
        </ModalHeader>
        <ModalBody>
            <Form>
                <FormGroup>
                    <FormLabel htmlFor="fileName">File name:</FormLabel>
                    <FormControl id="fileName" name="fileName" type="text" onChange={(e) => {
                        e.stopPropagation()
                        setFileName(e.target.value)
                    }} value={fileName} />
                </FormGroup>
                <FormGroup>
                    <FormLabel htmlFor="fileInp">File:</FormLabel>
                    <FormControl disabled={isDir} id="fileInp" name="fileInp" type="file" onChange={(e) => {
                        e.stopPropagation()
                        const file = (e.currentTarget as HTMLInputElement).files[0]
                        setFile(file)
                        setFileName(file.name)
                    }} />
                </FormGroup>
                <FormGroup>
                    <FormLabel htmlFor="isDirInp">Directory?</FormLabel>
                    <FormCheck name="isDirInp" id="isDirInp" type="switch" onChange={(e) => {
                        e.stopPropagation()
                        setIsDir((e.currentTarget as HTMLInputElement).checked)
                    }} checked={isDir} />
                </FormGroup>
            </Form>
        </ModalBody>
        <ModalFooter>
            <Button type="button" onClick={async (e) => {
                e.stopPropagation()
                if (!fileName) {
                    setError("Please Enter a filename!")
                    return
                }
                if (!file && !isDir) {
                    setError("Please Enter a file!")
                    return

                }

                if (isDir){
                    const newFile =await postDirectory(filePath,fileName, csrf)
                    addFile(filePath ,newFile)
                    return
                }
                const reader = new FileReader()
                reader.onload = async (e) => {
                    const data = reader.result as ArrayBuffer
                    const newFile : FileData = await postFile(filePath, fileName, data, csrf)
                    addFile(filePath,newFile)
                    hideModal()

                };
                reader.readAsArrayBuffer(file)

            }} variant="success">Add File</Button>
            <Button type="button" onClick={(e) => {
                e.stopPropagation()
                hideModal()
            }} variant="success">Cancel</Button>
        </ModalFooter>
    </ModalDialog></Modal>

}
